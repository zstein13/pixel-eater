/**
 * @file power_mgr.c
 * @brief Power management FSM implementation, RP2040 light/dormant sleep handling, and RAM telemetry.
 */

#include "power_mgr/power_mgr.h"
#include "hardware/gpio.h"
#include "hardware/sync.h"
#include "pico/low_power.h"

/**
 * @brief Record a power state transition, accumulate dwell time, and log the event.
 *
 * @param[in,out] pm Pointer to the @ref power_mgr_t instance.
 * @param[in] next_state Target @ref power_state_t to enter.
 * @param[in] cause Triggering @ref power_cause_t for the transition.
 */
static void power_mgr_transition(power_mgr_t *pm, power_state_t next_state,
                                 power_cause_t cause) {
  absolute_time_t now = get_absolute_time();
  int64_t elapsed_us = absolute_time_diff_us(pm->state_entry_time, now);
  if (elapsed_us < 0) {
    elapsed_us = 0;
  }

  // Note: during RP2040 dormant mode (ROSC), the system timer stops, so
  // dwell_us[POWER_SLEEP] only captures transition software overhead; actual
  // dormant duration is tracked externally on the wattmeter/replay timeline.
  pm->dwell_us[pm->state] += (uint64_t)elapsed_us;

  uint32_t idx = pm->transition_count % POWER_LOG_CAPACITY;
  pm->log[idx] = (power_log_entry_t){
      .seq = pm->transition_count,
      .from_state = pm->state,
      .to_state = next_state,
      .cause = cause,
      .prev_dwell_ms = (uint32_t)(elapsed_us / 1000),
  };
  pm->transition_count++;
  pm->state = next_state;
  pm->state_entry_time = now;
}

/**
 * @brief Transition from @ref POWER_IDLE or @ref POWER_SLEEP back to @ref POWER_ACTIVE.
 *
 * Updates @c last_input_time, logs the transition, marks @c game->display_dirty
 * as @c true, and turns on/flushes the OLED display when @ref POWER_USE_OLED_GATING
 * is enabled.
 *
 * @param[in,out] pm Pointer to the @ref power_mgr_t instance.
 * @param[in,out] game Pointer to the @ref game_state_t instance to mark dirty.
 * @param[in,out] display Pointer to the `ssd1306_t` display instance.
 * @param[in] cause Wake reason recorded in the transition log.
 */
static void power_mgr_wake_to_active(power_mgr_t *pm, game_state_t *game,
                                     ssd1306_t *display, power_cause_t cause) {
  pm->last_input_time = get_absolute_time();
  power_mgr_transition(pm, POWER_ACTIVE, cause);
  game->display_dirty = true;

#if POWER_USE_OLED_GATING
  ssd1306_poweron(display);
  ssd1306_show(display);
#else
  (void)display;
#endif
}

/**
 * @brief Enter RP2040 dormant mode on ROSC and restore peripherals upon button wakeup.
 *
 * Waits for any held button press to release, guards the sleep-entry window
 * against last-moment pending inputs with interrupts disabled, disables the
 * runtime GPIO IRQ, drives the onboard LED low, enters dormant sleep until
 * @c pm->button_pin goes low, waits @ref WAKE_DEBOUNCE_MS, invokes
 * @c pm->wake_restore_cb, clears pending button flags, increments
 * @c sleep_wake_count, and transitions back to @ref POWER_ACTIVE.
 *
 * @param[in,out] pm Pointer to the @ref power_mgr_t instance.
 * @param[in,out] game Pointer to the @ref game_state_t instance.
 * @param[in,out] display Pointer to the `ssd1306_t` display instance.
 */
static void power_mgr_enter_dormant(power_mgr_t *pm, game_state_t *game,
                                    ssd1306_t *display) {
  // Wait if the wake button is currently held low so dormant does not re-wake
  // immediately.
  while (!gpio_get(pm->button_pin)) {
    sleep_ms(10);
  }

  // Guard the sleep-entry window so an input arriving right at the 60 s mark
  // cannot be lost between checking input flags and arming dormant wake.
  uint32_t irq_state = save_and_disable_interrupts();
  bool input_pending = (pm->button_irq_pending && *pm->button_irq_pending) ||
                       !gpio_get(pm->button_pin);
  if (input_pending) {
    if (pm->button_irq_pending) {
      *pm->button_irq_pending = false;
    }
    restore_interrupts(irq_state);
    power_mgr_wake_to_active(pm, game, display, POWER_CAUSE_SLEEP_RACE_ABORT);
    return;
  }

  // Disable normal runtime GPIO IRQ while dormant wake takes over the pin
  gpio_set_irq_enabled(pm->button_pin, GPIO_IRQ_EDGE_FALL | GPIO_IRQ_EDGE_RISE,
                       false);
  restore_interrupts(irq_state);

  gpio_put(pm->led_pin, 0);

  // Enter RP2040 dormant mode on ROSC (lowest current); GP15 LOW wakes MCU.
  low_power_dormant_until_gpio_pin_state(pm->button_pin, false, false,
                                         DORMANT_CLOCK_SOURCE_ROSC, NULL);

  // Let wake button bounce settle while runtime IRQ is still disabled, then
  // restore ADC/I2C/GPIO IRQ and clear any pending press flag.
  sleep_ms(WAKE_DEBOUNCE_MS);
  if (pm->wake_restore_cb) {
    pm->wake_restore_cb(pm->wake_restore_ctx);
  }
  if (pm->button_irq_pending) {
    uint32_t wake_irq = save_and_disable_interrupts();
    *pm->button_irq_pending = false;
    restore_interrupts(wake_irq);
  }

  pm->sleep_wake_count++;
  pm->state_entry_time = get_absolute_time();
  power_mgr_wake_to_active(pm, game, display, POWER_CAUSE_BUTTON);
}

/**
 * @brief Initialize power manager state, timestamps, and RAM telemetry log.
 *
 * @param[out] pm Pointer to the @ref power_mgr_t structure to initialize.
 * @param[in] button_pin Active-low GPIO pin number for the pause/wake button.
 * @param[in] led_pin GPIO pin number for the onboard LED.
 * @param[in,out] button_irq_pending Optional pointer to the ISR pending-press flag.
 * @param[in] wake_restore_cb Optional callback invoked after dormant wakeup to restore peripherals.
 * @param[in] wake_restore_ctx Opaque user context pointer passed to @p wake_restore_cb.
 */
void power_mgr_init(power_mgr_t *pm, uint button_pin, uint led_pin,
                    volatile bool *button_irq_pending,
                    power_mgr_wake_cb_t wake_restore_cb,
                    void *wake_restore_ctx) {
  *pm = (power_mgr_t){0};
  pm->state = POWER_ACTIVE;
  pm->last_input_time = get_absolute_time();
  pm->state_entry_time = pm->last_input_time;
  pm->button_pin = button_pin;
  pm->led_pin = led_pin;
  pm->button_irq_pending = button_irq_pending;
  pm->wake_restore_cb = wake_restore_cb;
  pm->wake_restore_ctx = wake_restore_ctx;
}

/**
 * @brief Advance the power state machine for one main-loop tick.
 *
 * Evaluates user activity and inactivity timers to transition between
 * @ref POWER_ACTIVE, @ref POWER_IDLE, and @ref POWER_SLEEP, applying OLED
 * power gating and CPU sleep behaviors according to @ref POWER_BUILD.
 *
 * @param[in,out] pm Pointer to the initialized @ref power_mgr_t instance.
 * @param[in,out] game Pointer to the @ref game_state_t session preserved across power states.
 * @param[in,out] display Pointer to the `ssd1306_t` OLED display instance.
 * @param[in] joystick_active @c true if joystick movement outside the deadband occurred on this tick.
 * @param[in] button_pressed @c true if a debounced button press was consumed on this tick.
 * @return @c true if the caller should skip active frame processing on this tick
 *         (during @ref POWER_IDLE / @ref POWER_SLEEP or immediately after consuming a wake event);
 *         @c false when normal active frame processing should proceed.
 */
bool power_mgr_step(power_mgr_t *pm, game_state_t *game, ssd1306_t *display,
                    bool joystick_active, bool button_pressed) {
  bool has_input = joystick_active || button_pressed;
  absolute_time_t now = get_absolute_time();

  if (pm->state == POWER_ACTIVE) {
    if (has_input) {
      pm->last_input_time = now;
      return false;
    }

    int64_t inactive_ms = absolute_time_diff_us(pm->last_input_time, now) / 1000;
    if (inactive_ms >= IDLE_TIMEOUT_MS) {
      if (game->screen_state == PLAY) {
        game->screen_state = PAUSE;
        game->display_dirty = true;
      }
      power_mgr_transition(pm, POWER_IDLE, POWER_CAUSE_INACTIVITY_10S);
#if POWER_USE_OLED_GATING
      ssd1306_poweroff(display);
#endif
      return true;
    }
    return false;
  }

  if (pm->state == POWER_IDLE) {
    if (has_input) {
      power_cause_t cause =
          button_pressed ? POWER_CAUSE_BUTTON : POWER_CAUSE_JOYSTICK;
      power_mgr_wake_to_active(pm, game, display, cause);
      return true;
    }

#if POWER_USE_CPU_SLEEP
    int64_t inactive_ms = absolute_time_diff_us(pm->last_input_time, now) / 1000;
    if (inactive_ms >= SLEEP_TIMEOUT_MS) {
      power_mgr_transition(pm, POWER_SLEEP, POWER_CAUSE_INACTIVITY_60S);
      return true;
    }
    low_power_sleep_for_ms(IDLE_POLL_PERIOD_MS, NULL, false);
#else
    sleep_ms(IDLE_POLL_PERIOD_MS);
#endif
    return true;
  }

  // POWER_SLEEP (only entered when POWER_USE_CPU_SLEEP is enabled)
  power_mgr_enter_dormant(pm, game, display);
  return true;
}

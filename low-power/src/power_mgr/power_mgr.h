/**
 * @file power_mgr.h
 * @brief Centralized power management state machine, build policy macros, and RAM telemetry logging.
 */

#ifndef POWER_MGR_H
#define POWER_MGR_H

#include "game-lib/game.h"
#include "pico/time.h"
#include "ssd1306-lib/ssd1306.h"
#include <stdbool.h>
#include <stdint.h>

/**
 * @brief Build variant selector controlling display and CPU power optimizations.
 *
 * - `0`: B0 (Reference: CPU stays awake, OLED stays on)
 * - `1`: B1 (Display gating: OLED off at 10 s inactivity, CPU stays awake)
 * - `2`: B2 (CPU sleep: light sleep at 10 s, dormant at 60 s, OLED stays on)
 * - `3`: B3 (Combined: OLED gating + CPU light sleep + dormant; default)
 */
#ifndef POWER_BUILD
#define POWER_BUILD 3
#endif

/**
 * @brief Compile-time toggle for diagnostic USB stdio RAM log dumping.
 *
 * Keep @c 0 (default) during power and latency measurements so USB/UART stdio
 * remains completely disabled. Set to @c 1 via CMake (`-DPOWER_DIAG_LOG=1`) to
 * print RAM transition/dwell logs over USB CDC.
 */
#ifndef POWER_DIAG_LOG
#define POWER_DIAG_LOG 0
#endif

/** @name Build Policy & Timing Configuration
 * @{
 */
#define POWER_USE_OLED_GATING ((POWER_BUILD == 1) || (POWER_BUILD == 3)) /**< Non-zero when OLED power gating (B1/B3) is active. */
#define POWER_USE_CPU_SLEEP ((POWER_BUILD == 2) || (POWER_BUILD == 3))   /**< Non-zero when CPU light sleep and dormant sleep (B2/B3) are active. */

#define IDLE_TIMEOUT_MS 10000    /**< Inactivity threshold in milliseconds before entering @ref POWER_IDLE. */
#define SLEEP_TIMEOUT_MS 60000   /**< Total inactivity threshold in milliseconds before entering @ref POWER_SLEEP. */
#define IDLE_POLL_PERIOD_MS 40   /**< Polling/light-sleep interval in milliseconds during @ref POWER_IDLE. */
#define WAKE_DEBOUNCE_MS 20      /**< Post-wake settling delay in milliseconds after exiting RP2040 dormant mode. */
#define POWER_LOG_CAPACITY 64    /**< Circular buffer capacity (entries) for @ref power_mgr_t::log. */
/** @} */

/**
 * @brief System power states managed by @ref power_mgr_t.
 *
 * Physical power OFF is controlled externally by the mechanical battery switch.
 */
typedef enum {
  POWER_ACTIVE = 0, /**< Active gameplay/UI state with full-rate frame execution. */
  POWER_IDLE,       /**< Low-activity idle state (game paused in RAM; optional OLED off and 40 ms light sleep). */
  POWER_SLEEP,      /**< Deep RP2040 dormant mode on ROSC woken by an active-low button press. */
} power_state_t;

/**
 * @brief Recorded trigger reason for each power state transition.
 */
typedef enum {
  POWER_CAUSE_INIT = 0,         /**< Initial boot/setup state. */
  POWER_CAUSE_INACTIVITY_10S,   /**< Inactivity reached @ref IDLE_TIMEOUT_MS (10 s). */
  POWER_CAUSE_INACTIVITY_60S,   /**< Total inactivity reached @ref SLEEP_TIMEOUT_MS (60 s). */
  POWER_CAUSE_JOYSTICK,         /**< Valid joystick movement outside the resting deadband. */
  POWER_CAUSE_BUTTON,           /**< Debounced button press or dormant GPIO wakeup. */
  POWER_CAUSE_SLEEP_RACE_ABORT, /**< Pending button input detected inside the pre-dormant critical section. */
} power_cause_t;

/**
 * @brief Single state transition entry stored in the RAM telemetry ring buffer.
 */
typedef struct {
  uint32_t seq;              /**< Monotonic transition sequence number. */
  power_state_t from_state;  /**< Power state exited by this transition. */
  power_state_t to_state;    /**< Power state entered by this transition. */
  power_cause_t cause;       /**< Cause that triggered this transition. */
  uint32_t prev_dwell_ms;    /**< Dwell time in @ref from_state in milliseconds before transitioning. */
} power_log_entry_t;

/**
 * @brief Callback invoked after dormant mode restores clocks to reinitialize board peripherals.
 *
 * @param[in,out] ctx Opaque user context pointer supplied to @ref power_mgr_init().
 */
typedef void (*power_mgr_wake_cb_t)(void *ctx);

/**
 * @brief Centralized power manager runtime state, hardware bindings, and RAM telemetry.
 */
typedef struct {
  power_state_t state;                          /**< Current active power state. */
  absolute_time_t last_input_time;              /**< Timestamp of the most recent valid user input. */
  absolute_time_t state_entry_time;             /**< Timestamp when the current @ref state was entered. */
  uint64_t dwell_us[3];                         /**< Cumulative dwell time in microseconds indexed by @ref power_state_t. */
  uint32_t sleep_wake_count;                    /**< Number of completed dormant sleep/wake cycles. */
  uint32_t transition_count;                    /**< Total number of state transitions recorded. */
  power_log_entry_t log[POWER_LOG_CAPACITY];    /**< Ring buffer storing the latest @ref POWER_LOG_CAPACITY transitions. */
  uint button_pin;                              /**< Active-low GPIO pin used for pause and dormant wakeup. */
  uint led_pin;                                 /**< Onboard LED GPIO pin driven low prior to dormant sleep. */
  uint32_t low_leakage_exclude_mask;            /**< Bitmask of GPIOs preserved during pre-dormant low-leakage setup (0 disables). */
  volatile bool *button_irq_pending;            /**< Optional pointer to ISR-set pending button flag cleared across sleep/wake. */
  power_mgr_wake_cb_t wake_restore_cb;          /**< Optional callback to reinitialize peripherals after dormant wakeup. */
  void *wake_restore_ctx;                       /**< Opaque context pointer forwarded to @ref wake_restore_cb. */
} power_mgr_t;

/**
 * @brief Initialize power manager state, timestamps, and RAM telemetry log.
 *
 * @param[out] pm Pointer to the @ref power_mgr_t structure to initialize.
 * @param[in] button_pin Active-low GPIO pin number for the pause/wake button.
 * @param[in] led_pin GPIO pin number for the onboard LED.
 * @param[in] low_leakage_exclude_mask Bitmask of GPIOs excluded from pre-dormant low-leakage configuration (0 to skip).
 * @param[in,out] button_irq_pending Optional pointer to the ISR pending-press flag.
 * @param[in] wake_restore_cb Optional callback invoked after dormant wakeup to restore peripherals.
 * @param[in] wake_restore_ctx Opaque user context pointer passed to @p wake_restore_cb.
 */
void power_mgr_init(power_mgr_t *pm, uint button_pin, uint led_pin,
                    uint32_t low_leakage_exclude_mask,
                    volatile bool *button_irq_pending,
                    power_mgr_wake_cb_t wake_restore_cb,
                    void *wake_restore_ctx);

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
                    bool joystick_active, bool button_pressed);

/**
 * @brief Return a human-readable string for a @ref power_state_t value.
 *
 * @param[in] state Power state enum value.
 * @return Null-terminated static string label.
 */
const char *power_mgr_state_name(power_state_t state);

/**
 * @brief Return a human-readable string for a @ref power_cause_t value.
 *
 * @param[in] cause Transition cause enum value.
 * @return Null-terminated static string label.
 */
const char *power_mgr_cause_name(power_cause_t cause);

#if POWER_DIAG_LOG
/**
 * @brief Print accumulated state dwell times and transition ring-buffer entries over stdio.
 *
 * @param[in] pm Pointer to the initialized @ref power_mgr_t instance.
 */
void power_mgr_dump_log(const power_mgr_t *pm);
#endif

#endif // POWER_MGR_H

#ifndef POWER_MGR_H
#define POWER_MGR_H

#include "game-lib/game.h"
#include "pico/time.h"
#include "ssd1306-lib/ssd1306.h"
#include <stdbool.h>
#include <stdint.h>

// Build variant selection:
//   0 = B0 (Reference: CPU awake, OLED on)
//   1 = B1 (Display gating: OLED off at 10 s, CPU awake)
//   2 = B2 (CPU sleep: light sleep at 10 s, dormant at 60 s, OLED stays on)
//   3 = B3 (Combined: OLED gating + CPU light sleep + dormant)
#ifndef POWER_BUILD
#define POWER_BUILD 3
#endif

#define POWER_USE_OLED_GATING ((POWER_BUILD == 1) || (POWER_BUILD == 3))
#define POWER_USE_CPU_SLEEP ((POWER_BUILD == 2) || (POWER_BUILD == 3))

#define IDLE_TIMEOUT_MS 10000
#define SLEEP_TIMEOUT_MS 60000
#define IDLE_POLL_PERIOD_MS 40
#define WAKE_DEBOUNCE_MS 20
#define POWER_LOG_CAPACITY 64

// Power states (physical OFF is handled by the external mechanical switch)
typedef enum {
  POWER_ACTIVE = 0,
  POWER_IDLE,
  POWER_SLEEP,
} power_state_t;

// Recorded cause for each power state transition
typedef enum {
  POWER_CAUSE_INIT = 0,
  POWER_CAUSE_INACTIVITY_10S,
  POWER_CAUSE_INACTIVITY_60S,
  POWER_CAUSE_JOYSTICK,
  POWER_CAUSE_BUTTON,
  POWER_CAUSE_SLEEP_RACE_ABORT,
} power_cause_t;

typedef struct {
  uint32_t seq;
  power_state_t from_state;
  power_state_t to_state;
  power_cause_t cause;
  uint32_t prev_dwell_ms;
} power_log_entry_t;

typedef void (*power_mgr_wake_cb_t)(void *ctx);

typedef struct {
  power_state_t state;
  absolute_time_t last_input_time;
  absolute_time_t state_entry_time;
  uint64_t dwell_us[3];
  uint32_t sleep_wake_count;
  uint32_t transition_count;
  power_log_entry_t log[POWER_LOG_CAPACITY];
  uint button_pin;
  uint led_pin;
  volatile bool *button_irq_pending;
  power_mgr_wake_cb_t wake_restore_cb;
  void *wake_restore_ctx;
} power_mgr_t;

// Initialize power manager state, timestamps, and RAM telemetry log
void power_mgr_init(power_mgr_t *pm, uint button_pin, uint led_pin,
                    volatile bool *button_irq_pending,
                    power_mgr_wake_cb_t wake_restore_cb,
                    void *wake_restore_ctx);

// Advance power state machine for one tick.
// Returns true if the caller should skip active frame processing on this tick
// (e.g., during IDLE/SLEEP or immediately after consuming a wake event).
bool power_mgr_step(power_mgr_t *pm, game_state_t *game, ssd1306_t *display,
                    bool joystick_active, bool button_pressed);

#endif // POWER_MGR_H
/**
 * @file replay.h
 * @brief Opt-in deterministic input replay engine for Experiment B (10-minute usage cycle).
 */

#ifndef REPLAY_H
#define REPLAY_H

#include "game-lib/game.h"
#include "pico/time.h"
#include "power_mgr/power_mgr.h"
#include <stdbool.h>
#include <stdint.h>

/**
 * @brief Compile-time toggle enabling the deterministic Experiment B input replay.
 *
 * Keep @c 0 (default) for normal handheld operation, Experiment A, and
 * Experiment C. Set to @c 1 via CMake (`-DPOWER_REPLAY_MODE=1`) for
 * repeatable 10-minute Experiment B runs across `B0`–`B3`.
 */
#ifndef POWER_REPLAY_MODE
#define POWER_REPLAY_MODE 0
#endif

/**
 * @brief Duration in milliseconds of each scripted active gameplay phase.
 *
 * Defaults to `120000` ms (`120 s`) for the standard 600-second Experiment B
 * cycle (`0–120 s` active, `120–480 s` silent, `480–600 s` wake + active).
 */
#ifndef REPLAY_ACTIVE_DURATION_MS
#define REPLAY_ACTIVE_DURATION_MS 120000
#endif

/**
 * @brief Phases of the two-segment Experiment B replay cycle.
 */
typedef enum {
  REPLAY_ACTIVE_1 = 0,  /**< Boot-anchored active gameplay phase (`0–120 s`). */
  REPLAY_INACTIVE_WAIT, /**< Silent phase (`120–480 s`): injection disabled, awaiting external `GP15` wake. */
  REPLAY_ACTIVE_2,      /**< Wake-anchored active gameplay phase (`480–600 s`). */
  REPLAY_DONE,          /**< Post-600 s state: injection permanently stopped for this run. */
} replay_phase_t;

/**
 * @brief Runtime state for the Experiment B deterministic input replay controller.
 */
typedef struct {
  replay_phase_t phase;             /**< Current replay stage. */
  absolute_time_t phase_start_time; /**< Reference timestamp anchoring the active phase. */
  bool start_button_sent;           /**< Whether the initial `START -> PLAY` button pulse was emitted. */
  bool unpause_button_sent;         /**< Whether the post-wake `PAUSE -> PLAY` button pulse was emitted. */
} replay_t;

#if POWER_REPLAY_MODE

/**
 * @brief Initialize replay state and anchor Phase 1 (`0–120 s`) to the current timestamp.
 *
 * Call immediately before entering the main loop (after boot I²C discovery).
 *
 * @param[out] replay Pointer to the @ref replay_t instance to initialize.
 */
void replay_init(replay_t *replay);

/**
 * @brief Anchor Phase 2 (`480–600 s`) when the external `GP15` wake restores @ref POWER_ACTIVE.
 *
 * Because the RP2040 system timer pauses during ROSC dormant mode (`B2`/`B3`),
 * Phase 2 must be anchored to the wake event rather than boot time.
 *
 * @param[in,out] replay Pointer to the initialized @ref replay_t instance.
 */
void replay_on_wake(replay_t *replay);

/**
 * @brief Override input events during scripted active windows (`0–120 s` and `480–600 s`).
 *
 * Leaves @p move and @p button_pressed untouched during @ref REPLAY_INACTIVE_WAIT
 * and @ref REPLAY_DONE so real hardware controls inactivity and external wake.
 *
 * @param[in,out] replay Pointer to the initialized @ref replay_t instance.
 * @param[in] pm_state Current @ref power_state_t from the power manager.
 * @param[in,out] move Pointer to the joystick movement vector for this tick.
 * @param[in,out] button_pressed Pointer to the button-press flag for this tick.
 */
void replay_apply_input(replay_t *replay, power_state_t pm_state, Pixel *move,
                        bool *button_pressed);

#else

static inline void replay_init(replay_t *replay) { (void)replay; }
static inline void replay_on_wake(replay_t *replay) { (void)replay; }
static inline void replay_apply_input(replay_t *replay, power_state_t pm_state,
                                      Pixel *move, bool *button_pressed) {
  (void)replay;
  (void)pm_state;
  (void)move;
  (void)button_pressed;
}

#endif // POWER_REPLAY_MODE

#endif // REPLAY_H

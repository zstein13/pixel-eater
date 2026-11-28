/**
 * @file replay.c
 * @brief Experiment B deterministic input replay implementation.
 */

#include "replay/replay.h"

#if POWER_REPLAY_MODE

#if POWER_DIAG_LOG
#include <stdio.h>
#endif

#define REPLAY_START_BUTTON_MS 500
#define REPLAY_PHASE1_MOVE_MS 1000
#define REPLAY_UNPAUSE_BUTTON_MS 100
#define REPLAY_PHASE2_MOVE_MS 500

typedef struct {
  uint32_t duration_ms;
  Pixel move;
} replay_step_t;

// 6.5 s asymmetric movement pattern (max gap 0.5 s << 10 s IDLE timeout) so the
// avatar traverses the playfield, collects dots, and exercises OLED updates.
static const replay_step_t k_replay_pattern[] = {
    {1500u, {1, 0}},  {500u, {0, 0}},  {1000u, {0, 1}},  {500u, {0, 0}},
    {1200u, {-1, 0}}, {500u, {0, 0}},  {800u, {0, -1}},  {500u, {0, 0}},
};

#define REPLAY_PATTERN_COUNT                                                   \
  (sizeof(k_replay_pattern) / sizeof(k_replay_pattern[0]))

static const uint32_t k_pattern_period_ms = 6500u;

/**
 * @brief Look up the deterministic movement vector for a given active offset.
 *
 * @param[in] active_ms Milliseconds elapsed since gameplay movement began.
 * @return Scripted @ref Pixel step for this tick.
 */
static Pixel replay_pattern_move(int64_t active_ms) {
  if (active_ms < 0) {
    return (Pixel){0, 0};
  }

  uint32_t slot_ms = (uint32_t)(active_ms % k_pattern_period_ms);
  uint32_t accum = 0;
  for (size_t i = 0; i < REPLAY_PATTERN_COUNT; i++) {
    accum += k_replay_pattern[i].duration_ms;
    if (slot_ms < accum) {
      return k_replay_pattern[i].move;
    }
  }
  return (Pixel){0, 0};
}

/**
 * @brief Drive a single timed active replay segment and advance on completion.
 *
 * @param[in,out] replay Replay controller instance.
 * @param[in] button_delay_ms Offset from segment start to emit the menu button pulse.
 * @param[in,out] button_sent One-shot guard tracking whether the button pulse was emitted.
 * @param[in] move_start_ms Offset from segment start to begin joystick moves.
 * @param[in] next_phase Replay state entered when @ref REPLAY_ACTIVE_DURATION_MS elapses.
 * @param[in] end_move Final @ref Pixel emitted on the boundary tick into @p next_phase.
 * @param[out] move Overridden joystick step for this tick.
 * @param[out] button_pressed Overridden button flag for this tick.
 */
static void replay_run_active_phase(replay_t *replay, int64_t button_delay_ms,
                                    bool *button_sent, int64_t move_start_ms,
                                    replay_phase_t next_phase, Pixel end_move,
                                    Pixel *move, bool *button_pressed) {
  int64_t elapsed_ms =
      absolute_time_diff_us(replay->phase_start_time, get_absolute_time()) /
      1000;
  if (elapsed_ms < 0) {
    elapsed_ms = 0;
  }

  *move = (Pixel){0, 0};
  *button_pressed = false;

  if (elapsed_ms >= (int64_t)REPLAY_ACTIVE_DURATION_MS) {
    // Emit a boundary movement (in Phase 1) so power_mgr stamps last_input_time
    // at exactly 120 s before injection shuts off for the inactive segment.
    *move = end_move;
    replay->phase = next_phase;
#if POWER_DIAG_LOG
    printf("[REPLAY] -> %s (elapsed=%lld ms)\n",
           (next_phase == REPLAY_INACTIVE_WAIT) ? "INACTIVE_WAIT" : "DONE",
           (long long)elapsed_ms);
#endif
    return;
  }

  if (!(*button_sent) && elapsed_ms >= button_delay_ms) {
    *button_sent = true;
    *button_pressed = true;
    return;
  }

  if (elapsed_ms >= move_start_ms) {
    *move = replay_pattern_move(elapsed_ms - move_start_ms);
  }
}

void replay_init(replay_t *replay) {
  replay->phase = REPLAY_ACTIVE_1;
  replay->phase_start_time = get_absolute_time();
  replay->start_button_sent = false;
  replay->unpause_button_sent = false;
#if POWER_DIAG_LOG
  printf("[REPLAY] init ACTIVE_1 (duration=%lu ms)\n",
         (unsigned long)REPLAY_ACTIVE_DURATION_MS);
#endif
}

void replay_on_wake(replay_t *replay) {
  if (replay->phase != REPLAY_INACTIVE_WAIT) {
    return;
  }

  replay->phase = REPLAY_ACTIVE_2;
  replay->phase_start_time = get_absolute_time();
  replay->unpause_button_sent = false;
#if POWER_DIAG_LOG
  printf("[REPLAY] wake -> ACTIVE_2 (duration=%lu ms)\n",
         (unsigned long)REPLAY_ACTIVE_DURATION_MS);
#endif
}

void replay_apply_input(replay_t *replay, power_state_t pm_state, Pixel *move,
                        bool *button_pressed) {
  if (replay->phase == REPLAY_INACTIVE_WAIT || replay->phase == REPLAY_DONE) {
    return;
  }

  if (pm_state != POWER_ACTIVE) {
    return;
  }

  if (replay->phase == REPLAY_ACTIVE_1) {
    replay_run_active_phase(replay, REPLAY_START_BUTTON_MS,
                            &replay->start_button_sent, REPLAY_PHASE1_MOVE_MS,
                            REPLAY_INACTIVE_WAIT, (Pixel){1, 0}, move,
                            button_pressed);
  } else if (replay->phase == REPLAY_ACTIVE_2) {
    replay_run_active_phase(replay, REPLAY_UNPAUSE_BUTTON_MS,
                            &replay->unpause_button_sent, REPLAY_PHASE2_MOVE_MS,
                            REPLAY_DONE, (Pixel){0, 0}, move, button_pressed);
  }
}

#endif // POWER_REPLAY_MODE

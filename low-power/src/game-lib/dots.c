/**
 * @file dots.c
 * @brief Deterministic xorshift32 PRNG and collectible dot spawning/movement logic.
 */

#include "game.h"

/**
 * @brief Advance and return the next value from a xorshift32 PRNG.
 *
 * Uses a deterministic xorshift32 state stored in @ref game_state_t so dot spawns
 * are reproducible across builds and preserved across IDLE/SLEEP transitions.
 * Resets @p *rng_state to @ref GAME_RNG_DEFAULT_SEED if it is zero.
 *
 * @param[in,out] rng_state Pointer to the 32-bit PRNG state variable.
 * @return Next pseudo-random 32-bit unsigned integer.
 */
uint32_t game_next_rand(uint32_t *rng_state) {
  uint32_t x = *rng_state;
  if (x == 0u) {
    x = GAME_RNG_DEFAULT_SEED;
  }
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  *rng_state = x;
  return x;
}

/**
 * @brief Generate a collectible dot at a pseudo-random playfield coordinate.
 *
 * Places the dot inside the lower playfield (`x` in `[0, DISPLAY_WIDTH - 1]`,
 * `y` in `[YELLOW_AREA_HEIGHT + 1, DISPLAY_HEIGHT - 2]`) with `left` and
 * `down` initialized to `false`.
 *
 * @param[in,out] rng_state Pointer to the 32-bit PRNG state variable.
 * @return Newly initialized @ref Dot instance.
 */
Dot getRandomDot(uint32_t *rng_state) {
  int min_y = YELLOW_AREA_HEIGHT + 1;
  int max_y_span = (DISPLAY_HEIGHT - 1) - min_y;
  int x = (int)(game_next_rand(rng_state) % DISPLAY_WIDTH);
  int y = min_y + (int)(game_next_rand(rng_state) % max_y_span);
  Dot dot = {x, y, false, false};
  return dot;
}

/**
 * @brief Advance a dot by one step and reflect off playfield boundaries.
 *
 * @param[in] dot Current dot position and movement direction.
 * @return Updated @ref Dot after moving and bouncing off edges if needed.
 */
Dot moveDot(Dot dot) {
  if (dot.left) {
    dot.x++;
  } else {
    dot.x--;
  }

  if (dot.down) {
    dot.y++;
  } else {
    dot.y--;
  }

  if (dot.x >= DISPLAY_WIDTH) {
    dot.left = false;
  } else if (dot.x <= 0) {
    dot.left = true;
  }

  if (dot.y >= DISPLAY_HEIGHT) {
    dot.down = false;
  } else if (dot.y <= YELLOW_AREA_HEIGHT + 1) {
    dot.down = true;
  }

  return dot;
}

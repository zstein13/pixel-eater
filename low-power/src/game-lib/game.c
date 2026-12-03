/**
 * @file game.c
 * @brief Game state lifecycle, boundary clamping, scoring, and collision helpers.
 */

#include "game.h"
#include <stdlib.h>

/**
 * @brief Populate all dot slots in the game state with pseudo-random dots.
 *
 * @param[in,out] state Pointer to the @ref game_state_t instance to update.
 */
void fill_dots(game_state_t *state) {
  for (int i = 0; i < MAX_DOTS; i++) {
    state->dots[i] = getRandomDot(&state->rng_state);
  }
}

/**
 * @brief Initialize a game state structure for a new session.
 *
 * Sets @c screen_state to @ref START, resets score and avatar position, selects
 * Continue in the pause menu, seeds the PRNG (falling back to
 * @ref GAME_RNG_DEFAULT_SEED when @p seed is zero), spawns dots, and sets
 * @c display_dirty to @c true.
 *
 * @param[out] state Pointer to the @ref game_state_t instance to initialize.
 * @param[in] seed Initial 32-bit PRNG seed, or @c 0 to use @ref GAME_RNG_DEFAULT_SEED.
 */
void game_state_init(game_state_t *state, uint32_t seed) {
  state->screen_state = START;
  state->score = 0;
  state->pixelEater = (Pixel){.x = AVATAR_START_X, .y = AVATAR_START_Y};
  state->pause_continue = true;
  state->rng_state = (seed != 0u) ? seed : GAME_RNG_DEFAULT_SEED;
  fill_dots(state);
  state->display_dirty = true;
}

/**
 * @brief Reset active gameplay progress and return to the start screen.
 *
 * Clears the score, resets the avatar to its starting coordinates, restores
 * @c pause_continue to @c true, respawns all dots using the current
 * @c rng_state, switches to @ref START, and marks @c display_dirty as @c true.
 *
 * @param[in,out] state Pointer to the @ref game_state_t instance to reset.
 */
void quit_game(game_state_t *state) {
  state->score = 0;
  state->screen_state = START;
  state->pixelEater = (Pixel){.x = AVATAR_START_X, .y = AVATAR_START_Y};
  state->pause_continue = true;
  fill_dots(state);
  state->display_dirty = true;
}

/**
 * @brief Increment the player score up to the 3-digit display limit.
 *
 * @param[in] score Current player score.
 * @return Incremented score, clamped to a maximum of @c 999.
 */
int increaseScore(int score) {
  if (score < 999) {
    score++;
  }
  return score;
}

/**
 * @brief Clamp a vertical sprite coordinate within playfield bounds.
 *
 * @param[in] y Candidate Y coordinate of the sprite's top edge.
 * @param[in] size Sprite height in pixels.
 * @return Clamped Y coordinate in `[YELLOW_AREA_HEIGHT + 1, DISPLAY_HEIGHT - size]`.
 */
int checkY(int y, int size) {
  if (y > DISPLAY_HEIGHT - size) {
    y = DISPLAY_HEIGHT - size;
  } else if (y < YELLOW_AREA_HEIGHT + 1) {
    y = YELLOW_AREA_HEIGHT + 1;
  }
  return y;
}

/**
 * @brief Clamp a horizontal sprite coordinate within display bounds.
 *
 * @param[in] x Candidate X coordinate of the sprite's left edge.
 * @param[in] size Sprite width in pixels.
 * @return Clamped X coordinate in `[0, DISPLAY_WIDTH - size]`.
 */
int checkX(int x, int size) {
  if (x > DISPLAY_WIDTH - size) {
    x = DISPLAY_WIDTH - size;
  } else if (x < 0) {
    x = 0;
  }
  return x;
}

/**
 * @brief Check whether the player avatar overlaps a collectible dot.
 *
 * Evaluates whether both horizontal and vertical distances between
 * @p avatar_center and @p dot are at most `SQUARE_SIZE / 2`.
 *
 * @param[in] avatar_center Center pixel coordinate of the player avatar.
 * @param[in] dot Target dot to test for collision.
 * @return @c true if a collision occurred, @c false otherwise.
 */
bool checkCollision(Pixel avatar_center, Dot dot) {
  return abs(avatar_center.x - dot.x) <= SQUARE_SIZE / 2 &&
         abs(avatar_center.y - dot.y) <= SQUARE_SIZE / 2;
}

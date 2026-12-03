/**
 * @file game.h
 * @brief Core gameplay constants, data structures, and helper declarations for PixelEater.
 */

#ifndef GAME_H
#define GAME_H

#include <stdbool.h>
#include <stdint.h>

/** @name Hardware & Display Configuration
 * @{
 */
#define JOYSTICK_X_PIN 27         /**< GPIO pin connected to the joystick X-axis ADC input (GP27). */
#define JOYSTICK_Y_PIN 26         /**< GPIO pin connected to the joystick Y-axis ADC input (GP26). */
#define DISPLAY_HEIGHT 64         /**< OLED display height in pixels. */
#define DISPLAY_WIDTH 128         /**< OLED display width in pixels. */
#define YELLOW_AREA_HEIGHT 16     /**< Height in pixels of the top OLED header band (rows 0..15). */
#define SQUARE_SIZE 7             /**< Side length in pixels of the square player avatar. */
#define PIXEL_RADIUS 1.5          /**< Radius of each collectible dot drawn on the playfield. */
#define GAME_NAME "PixelEater"    /**< Game title string shown on the start screen and HUD. */
#define AVATAR_START_X 0          /**< Initial X coordinate of the avatar's top-left corner. */
#define AVATAR_START_Y 17         /**< Initial Y coordinate of the avatar's top-left corner. */
#define MAX_DOTS 10               /**< Number of active collectible dots on the playfield. */
#define GAME_RNG_DEFAULT_SEED 0x12345678u /**< Default non-zero seed for the deterministic xorshift32 PRNG. */
/** @} */

/**
 * @brief Collectible dot position and movement direction on the playfield.
 */
typedef struct {
  int x;     /**< Horizontal pixel coordinate of the dot center. */
  int y;     /**< Vertical pixel coordinate of the dot center. */
  bool left; /**< Horizontal movement flag (@c true increments @c x, @c false decrements @c x). */
  bool down; /**< Vertical movement flag (@c true increments @c y, @c false decrements @c y). */
} Dot;

/**
 * @brief 2D integer coordinate or directional movement step in pixels.
 */
typedef struct {
  int x; /**< Horizontal coordinate or X-axis step delta. */
  int y; /**< Vertical coordinate or Y-axis step delta. */
} Pixel;

/**
 * @brief Active screen state, kept separate from power state so UI context survives IDLE and SLEEP.
 */
typedef enum {
  START = 0, /**< Title / start menu screen. */
  PLAY,      /**< Active gameplay screen. */
  PAUSE,     /**< Pause menu screen. */
} screen_state_t;

/**
 * @brief Encapsulated gameplay session state preserved in RAM across IDLE and SLEEP.
 */
typedef struct {
  screen_state_t screen_state; /**< Current UI/gameplay screen. */
  int score;                   /**< Current player score (0..999). */
  Pixel pixelEater;            /**< Top-left pixel position of the player avatar square. */
  Dot dots[MAX_DOTS];          /**< Array of active collectible dots on the playfield. */
  bool pause_continue;         /**< Pause menu selection (@c true for Continue, @c false for Quit). */
  uint32_t rng_state;          /**< Internal state for the deterministic xorshift32 PRNG. */
  bool display_dirty;          /**< Flag indicating the OLED framebuffer must be redrawn and flushed. */
} game_state_t;

/** @name Deterministic PRNG and Dot Helpers
 * @{
 */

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
uint32_t game_next_rand(uint32_t *rng_state);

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
Dot getRandomDot(uint32_t *rng_state);

/**
 * @brief Advance a dot by one step and reflect off playfield boundaries.
 *
 * @param[in] dot Current dot position and movement direction.
 * @return Updated @ref Dot after moving and bouncing off edges if needed.
 */
Dot moveDot(Dot dot);

/** @} */

/** @name Game State & Gameplay Helpers
 * @{
 */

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
void game_state_init(game_state_t *state, uint32_t seed);

/**
 * @brief Populate all dot slots in the game state with pseudo-random dots.
 *
 * @param[in,out] state Pointer to the @ref game_state_t instance to update.
 */
void fill_dots(game_state_t *state);

/**
 * @brief Reset active gameplay progress and return to the start screen.
 *
 * Clears the score, resets the avatar to its starting coordinates, restores
 * @c pause_continue to @c true, respawns all dots using the current
 * @c rng_state, switches to @ref START, and marks @c display_dirty as @c true.
 *
 * @param[in,out] state Pointer to the @ref game_state_t instance to reset.
 */
void quit_game(game_state_t *state);

/**
 * @brief Increment the player score up to the 3-digit display limit.
 *
 * @param[in] score Current player score.
 * @return Incremented score, clamped to a maximum of @c 999.
 */
int increaseScore(int score);

/**
 * @brief Clamp a horizontal sprite coordinate within display bounds.
 *
 * @param[in] x Candidate X coordinate of the sprite's left edge.
 * @param[in] size Sprite width in pixels.
 * @return Clamped X coordinate in `[0, DISPLAY_WIDTH - size]`.
 */
int checkX(int x, int size);

/**
 * @brief Clamp a vertical sprite coordinate within playfield bounds.
 *
 * @param[in] y Candidate Y coordinate of the sprite's top edge.
 * @param[in] size Sprite height in pixels.
 * @return Clamped Y coordinate in `[YELLOW_AREA_HEIGHT + 1, DISPLAY_HEIGHT - size]`.
 */
int checkY(int y, int size);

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
bool checkCollision(Pixel avatar_center, Dot dot);

/** @} */

#endif // GAME_H

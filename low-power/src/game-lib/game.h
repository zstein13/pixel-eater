#ifndef GAME_H
#define GAME_H

#include <stdbool.h>
#include <stdint.h>

// Game defines
#define JOYSTICK_X_PIN 27
#define JOYSTICK_Y_PIN 26
#define DISPLAY_HEIGHT 64
#define DISPLAY_WIDTH 128
#define YELLOW_AREA_HEIGHT 16
#define SQUARE_SIZE 7
#define PIXEL_RADIUS 1.5
#define GAME_NAME "PixelEater"
#define AVATAR_START_X 0
#define AVATAR_START_Y 17
#define MAX_DOTS 10
#define GAME_RNG_DEFAULT_SEED 0x12345678u

// Dot struct
typedef struct {
  int x;
  int y;
  bool left;
  bool down;
} Dot;

// Pixel struct
typedef struct {
  int x;
  int y;
} Pixel;

// Active screen state (kept separate from power state so screen survives IDLE/SLEEP)
typedef enum {
  START = 0,
  PLAY,
  PAUSE,
} screen_state_t;

// Encapsulated gameplay state preserved in RAM across IDLE and SLEEP
typedef struct {
  screen_state_t screen_state;
  int score;
  Pixel pixelEater;
  Dot dots[MAX_DOTS];
  bool pause_continue;
  uint32_t rng_state;
  bool display_dirty;
} game_state_t;

// Deterministic PRNG and dot helpers
uint32_t game_next_rand(uint32_t *rng_state);
Dot getRandomDot(uint32_t *rng_state);
Dot moveDot(Dot dot);

// Game state & gameplay helpers
void game_state_init(game_state_t *state, uint32_t seed);
void fill_dots(game_state_t *state);
void quit_game(game_state_t *state);
int increaseScore(int score);
int checkX(int x, int size);
int checkY(int y, int size);
bool checkCollision(Pixel avatar_center, Dot dot);

#endif // GAME_H

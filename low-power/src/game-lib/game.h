#ifndef GAME_H
#define GAME_H

#include <stdbool.h>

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

// Screen State struct
typedef enum {
  START = 0,
  PLAY,
  PAUSE,
} screen_state_t;

// Power Manager struct
typedef enum{
  ACTIVE = 0,
  IDLE,
  SLEEP
} power_mgr_t;

// Game State struct
typedef struct {
  screen_state_t screen_state;
  power_mgr_t power_mgr;
  int score;
  Pixel pixelEater;
  Dot dots[MAX_DOTS];
  bool pause_continue;
} game_state_t;

// Dot helpers
Dot getRandomDot(void);
Dot moveDot(Dot dot);

// Game init function
void game_init(game_state_t *state);

#endif // GAME_H
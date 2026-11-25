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

// Dot struct
struct Dot {
  int x;
  int y;
  bool left;
  bool down;
};

// Pixel struct
struct pixel {
  int x;
  int y;
};

// Dot helpers
struct Dot getRandomDot(void);
struct Dot moveDot(struct Dot dot);

#endif // GAME_H
#include "game.h"
#include <stdlib.h>

void fill_dots(game_state_t *state) {
  for (int i = 0; i < MAX_DOTS; i++) {
    state->dots[i] = getRandomDot(&state->rng_state);
  }
}

void game_state_init(game_state_t *state, uint32_t seed) {
  state->screen_state = START;
  state->score = 0;
  state->pixelEater = (Pixel){.x = AVATAR_START_X, .y = AVATAR_START_Y};
  state->pause_continue = true;
  state->rng_state = (seed != 0u) ? seed : GAME_RNG_DEFAULT_SEED;
  fill_dots(state);
  state->display_dirty = true;
}

void quit_game(game_state_t *state) {
  state->score = 0;
  state->screen_state = START;
  state->pixelEater = (Pixel){.x = AVATAR_START_X, .y = AVATAR_START_Y};
  state->pause_continue = true;
  fill_dots(state);
  state->display_dirty = true;
}

int increaseScore(int score) {
  if (score < 999) {
    score++;
  }
  return score;
}

int checkY(int y, int size) {
  if (y > DISPLAY_HEIGHT - size) {
    y = DISPLAY_HEIGHT - size;
  } else if (y < YELLOW_AREA_HEIGHT + 1) {
    y = YELLOW_AREA_HEIGHT + 1;
  }
  return y;
}

int checkX(int x, int size) {
  if (x > DISPLAY_WIDTH - size) {
    x = DISPLAY_WIDTH - size;
  } else if (x < 0) {
    x = 0;
  }
  return x;
}

bool checkCollision(Pixel avatar_center, Dot dot) {
  return abs(avatar_center.x - dot.x) <= SQUARE_SIZE / 2 &&
         abs(avatar_center.y - dot.y) <= SQUARE_SIZE / 2;
}

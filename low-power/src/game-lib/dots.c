#include "game.h"

// Deterministic xorshift32 PRNG stored inside game_state_t so dot spawns are
// reproducible across B0-B3 runs and preserved across IDLE/SLEEP.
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

// Generate a random dot within the blue playfield (x: 0..127, y: 17..62)
Dot getRandomDot(uint32_t *rng_state) {
  int min_y = YELLOW_AREA_HEIGHT + 1;
  int max_y_span = (DISPLAY_HEIGHT - 1) - min_y;
  int x = (int)(game_next_rand(rng_state) % DISPLAY_WIDTH);
  int y = min_y + (int)(game_next_rand(rng_state) % max_y_span);
  Dot dot = {x, y, false, false};
  return dot;
}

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

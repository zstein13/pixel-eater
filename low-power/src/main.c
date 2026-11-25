#include "game-lib/game.h"
#include "hardware/adc.h"
#include "hardware/gpio.h"
#include "hardware/i2c.h"
#include "pico/low_power.h"
#include "pico/time.h"
#include "ssd1306-lib/ssd1306.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

// Pin & Timing Definitions
#define I2C_PORT PICO_DEFAULT_I2C
#define I2C_SDA PICO_DEFAULT_I2C_SDA_PIN
#define I2C_SCL PICO_DEFAULT_I2C_SCL_PIN
#define PAUSE_BUTTON_PIN 15
#define PICO_DEFAULT_LED_PIN 25
#define IDLE_TIMEOUT_MS 10000 // 10 s of inactivity transitions ACTIVE -> IDLE
#define SLEEP_TIMEOUT_MS                                                       \
  60000 // 60 s total inactivity transitions IDLE -> SLEEP
#define BUTTON_DEBOUNCE_US 20000 // 20 ms contact-bounce lockout window

// Initialize adc with the joystick pins
void init_joyStick() {
  adc_init();
  adc_gpio_init(JOYSTICK_X_PIN);
  adc_gpio_init(JOYSTICK_Y_PIN);
}

// Read the joystick input and output the direction the avatar should move
Pixel readJoyStick() {
  // Direction struct
  Pixel move = {0, 0};

  // Read the joystick input
  adc_select_input(0);
  uint adc_x_raw = adc_read();
  adc_select_input(1);
  uint adc_y_raw = adc_read();

  // Get x direction
  // If moving left
  if (adc_x_raw < 1500) {
    move.x = -1;
  }
  // if moving right
  else if (adc_x_raw > 2500) {
    move.x = 1;
  }

  // Get y direction
  // If moving down
  if (adc_y_raw < 1500) {
    move.y = 1;
  }
  // if moving up
  else if (adc_y_raw > 2500) {
    move.y = -1;
  }

  // Return the direction
  return move;
}

// Debounced rising-edge detector for the active-low pause/start button.
// Returns true on the single frame the button transitions from released to
// pressed, preventing held presses from rapid-toggling states and ignoring
// bounce < 20 ms.
bool read_button_press_edge(bool *prev_stable_down,
                            absolute_time_t *last_change_time) {
  bool raw_down =
      !gpio_get(PAUSE_BUTTON_PIN); // Invert because pin uses pull-up
  absolute_time_t now = get_absolute_time();

  if (raw_down != *prev_stable_down &&
      absolute_time_diff_us(*last_change_time, now) >= BUTTON_DEBOUNCE_US) {
    *prev_stable_down = raw_down;
    *last_change_time = now;
    return raw_down; // Only true on press edge (false on release edge)
  }

  return false;
}

// Format and draw the current score in the top-right header area
void drawScore(ssd1306_t *display, int score) {
  char formatted_score[12];
  snprintf(formatted_score, sizeof(formatted_score), "Score:%d", score);
  ssd1306_draw_string(display, 70, 1, 1, formatted_score);
}

void fill_dots(game_state_t *state) {
  // Fill the dots array with random dots
  for (int i = 0; i < MAX_DOTS; i++) {
    state->dots[i] = getRandomDot();
  }
}

// Initialize all game state fields for a fresh session at boot
void game_state_init(game_state_t *state) {
  state->screen_state = START;
  state->power_mgr = ACTIVE;
  state->score = 0;
  state->pixelEater = (Pixel){.x = AVATAR_START_X, .y = AVATAR_START_Y};
  fill_dots(state);
  state->pause_continue = true;
}

// Draw the game screen header (top 16-pixel yellow band: title, score, divider)
void init_gameScreen(ssd1306_t *display, const game_state_t *p) {
  drawScore(display, p->score);

  ssd1306_draw_square(display, 0, 14, 128, 2);
  ssd1306_draw_string(display, 1, 1, 1, GAME_NAME);
}

// Clear and render the title/start menu screen
void init_startScreen(ssd1306_t *display) {
  ssd1306_clear(display);
  ssd1306_draw_square(display, 0, 15, 128, 2);
  ssd1306_draw_string(display, 1, 0, 2, GAME_NAME);
  ssd1306_draw_string(display, 1, 45, 1, "Press Button to Start");
  ssd1306_show(display);
}

// Draw the pause menu overlay (score, divider, Continue/Quit options) and flush
// to OLED
void init_pauseScreen(ssd1306_t *display, const game_state_t *p) {
  drawScore(display, p->score);
  ssd1306_draw_string(display, 1, 0, 1, "Paused");
  ssd1306_draw_square(display, 0, 15, 128, 2);

  ssd1306_draw_string(display, 32, 25, 1, "Continue");
  ssd1306_draw_string(display, 32, 50, 1, "Quit");

  ssd1306_show(display);
}

// Reset the game state after quitting the game
void quit_game(game_state_t *game) {
  game->score = 0;
  game->screen_state = START;
  game->pixelEater = (Pixel){.x = AVATAR_START_X, .y = AVATAR_START_Y};
  fill_dots(game);
  game->pause_continue = true;
}

// Draw player avatar on the screen
void drawAvatar(ssd1306_t *display, Pixel avatar) {
  ssd1306_draw_square(display, avatar.x, avatar.y, SQUARE_SIZE, SQUARE_SIZE);
}

// Check if the square has eaten a dot on the screen
bool checkCollision(Pixel avatar_center, Dot dot) {
  if (abs(avatar_center.x - dot.x) <= SQUARE_SIZE / 2 &&
      abs(avatar_center.y - dot.y) <= SQUARE_SIZE / 2) {
    return true;
  } else {
    return false;
  }
}

// Check if Y is within the screen
int checkY(int y, int size) {
  if (y > 64 - size) {
    y = 64 - size;
  } else if (y < 17) {
    y = 17;
  }

  return y;
}

// Check if X is within the screen
int checkX(int x, int size) {
  if (x > 128 - size) {
    x = 128 - size;
  } else if (x < 0) {
    x = 0;
  }
  return x;
}

// Increase the score, Max score is 999 due to formatting
int increaseScore(int score) {
  if (score < 999) {
    score++;
  }
  return score;
}

void enter_dormant_sleep(ssd1306_t *display, bool *prev_button_down,
                         absolute_time_t *last_button_change,
                         absolute_time_t *last_input_time) {
  // Prevent immediate wake if the button is held down
  while (!gpio_get(PAUSE_BUTTON_PIN)) {
    sleep_ms(10);
  }

  // Shut off onboard LED, OLED, and flush UART/USB before stopping clocks
  gpio_put(PICO_DEFAULT_LED_PIN, 0);

  // Enter dormant mode using ROSC (lowest RP2040 power; wakes on GP15 LOW).
  low_power_dormant_until_gpio_pin_state(PAUSE_BUTTON_PIN, false, false,
                                         DORMANT_CLOCK_SOURCE_ROSC, NULL);

  // Re-initialize peripherals after clocks return (clk_adc was stopped)
  init_joyStick();
  i2c_init(i2c_default, 400 * 1000);
  gpio_put(PICO_DEFAULT_LED_PIN, 1);

  // Debounce and latch the current button state so the wake press is consumed
  sleep_ms(20);
  *prev_button_down = !gpio_get(PAUSE_BUTTON_PIN);
  *last_button_change = get_absolute_time();
  *last_input_time = get_absolute_time();

  // Turn OLED back on and push preserved framebuffer
  ssd1306_poweron(display);
  ssd1306_show(display);
}

// Draw the start screen
void start_frame(ssd1306_t *display, game_state_t *game, bool button_pressed) {
  init_startScreen(display);
  sleep_ms(50);

  if (button_pressed) {
    ssd1306_clear(display);
    game->screen_state = PLAY;
  }
}

// Draw a pause screen frame
void pause_frame(ssd1306_t *display, game_state_t *game, Pixel move,
                 bool button_pressed) {
  // Joystick movement selects continue or quit
  if (move.y == -1) {
    game->pause_continue = true;
  } else if (move.y == 1) {
    game->pause_continue = false;
  }

  // Clear buffer, draw selection dot next to active option, then draw menu text
  ssd1306_clear(display);
  if (game->pause_continue) {
    ssd1306_draw_circle(display, 20, 28, 2);
  } else {
    ssd1306_draw_circle(display, 20, 53, 2);
  }
  init_pauseScreen(display, game);
  sleep_ms(25);

  // Confirm highlighted option when button is pressed
  if (button_pressed) {
    ssd1306_clear(display);
    if (game->pause_continue) {
      game->screen_state = PLAY;
    } else {
      quit_game(game);
    }
  }
}

// Run one frame of active gameplay: move avatar, update dots/score, render full
// scene
void play_frame(ssd1306_t *display, game_state_t *game, Pixel move,
                bool button_pressed) {
  // Adjust the x and y position of the avatar within screen bounds
  game->pixelEater.x = checkX(game->pixelEater.x + move.x, SQUARE_SIZE);
  game->pixelEater.y = checkY(game->pixelEater.y + move.y, SQUARE_SIZE);

  Pixel avatar_center = {game->pixelEater.x + SQUARE_SIZE / 2,
                         game->pixelEater.y + SQUARE_SIZE / 2};

  // Update dots and check collisions
  for (int i = 0; i < MAX_DOTS; i++) {
    if (game->score >= 10) {
      game->dots[i] = moveDot(game->dots[i]);
    }
    if (checkCollision(avatar_center, game->dots[i])) {
      game->score = increaseScore(game->score);
      game->dots[i] = getRandomDot();
    }
  }

  // Render complete frame (clear -> header -> dots -> avatar -> push to OLED)
  ssd1306_clear(display);
  init_gameScreen(display, game);
  for (int i = 0; i < MAX_DOTS; i++) {
    ssd1306_draw_circle(display, game->dots[i].x, game->dots[i].y,
                        PIXEL_RADIUS);
  }
  drawAvatar(display, game->pixelEater);
  ssd1306_show(display);
  sleep_ms(25);

  // Pause game if button is pressed
  if (button_pressed) {
    ssd1306_clear(display);
    game->screen_state = PAUSE;
  }
}

// Scan the I2C bus and return the address found (or 0 if none)
uint8_t scan_i2c() {
  printf("\n=== Scanning I2C bus (SDA=GP%d/Pin6, SCL=GP%d/Pin7) ===\n", I2C_SDA,
         I2C_SCL);
  uint8_t found_addr = 0;
  for (int addr = 0x08; addr < 0x78; ++addr) {
    uint8_t rxdata;
    int ret = i2c_read_blocking(i2c_default, addr, &rxdata, 1, false);
    if (ret >= 0) {
      printf("  >>> FOUND I2C device at address: 0x%02X <<<\n", addr);
      found_addr = addr;
    }
  }
  if (found_addr == 0) {
    printf("  [!] No I2C devices responded on bus.\n");
    printf("      Check wiring: SDA->GP4(Pin 6), SCL->GP5(Pin 7), VCC->3V3(Pin "
           "36), GND->GND\n");
  }
  printf("========================================================\n\n");
  return found_addr;
}

int main() {
  stdio_init_all();

  game_state_t game;
  game_state_init(&game);

  // Turn on onboard LED as a power/activity indicator
  gpio_init(PICO_DEFAULT_LED_PIN);
  gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
  gpio_put(PICO_DEFAULT_LED_PIN, 1);

  // ADC Initialisation + Joystick pins
  init_joyStick();

  // Initialize Button pin
  gpio_init(PAUSE_BUTTON_PIN);
  gpio_set_dir(PAUSE_BUTTON_PIN, GPIO_IN);
  gpio_pull_up(PAUSE_BUTTON_PIN);

  // I2C Initialisation. Using it at 400Khz.
  i2c_init(i2c_default, 400 * 1000);

  gpio_set_function(I2C_SDA, GPIO_FUNC_I2C);
  gpio_set_function(I2C_SCL, GPIO_FUNC_I2C);
  gpio_pull_up(I2C_SDA);
  gpio_pull_up(I2C_SCL);

  // Wait for an OLED display to be detected on the I2C bus
  uint8_t oled_addr = 0;
  while (oled_addr == 0) {
    oled_addr = scan_i2c();
    if (oled_addr == 0) {
      // Blink LED to indicate waiting for display connection
      gpio_put(PICO_DEFAULT_LED_PIN, 0);
      sleep_ms(250);
      gpio_put(PICO_DEFAULT_LED_PIN, 1);
      sleep_ms(1750);
    }
  }

  // Turn LED solid ON once display is detected
  gpio_put(PICO_DEFAULT_LED_PIN, 1);
  printf("Initializing SSD1306 OLED at address 0x%02X...\n", oled_addr);

  // Initialize the display
  ssd1306_t display;
  display.external_vcc = false;
  ssd1306_init(&display, 128, 64, oled_addr, i2c_default);
  ssd1306_clear(&display);

  // Timestamps and state for inactivity tracking and button debouncing.
  // Initializing last_button_change to nil_time ensures the very first press is
  // never blocked by the 20 ms debounce lockout.
  absolute_time_t last_input_time = get_absolute_time();
  absolute_time_t last_button_change = nil_time;
  bool prev_button_down = false;

  // Main superloop: polls input once per iteration and routes
  // execution based on power_mgr (ACTIVE / IDLE / SLEEP) and screen_state.
  while (true) {
    // Sample joystick and button once up front so timers and frame handlers
    // agree on the exact same input snapshot for this tick.
    Pixel move = readJoyStick();
    bool button_pressed =
        read_button_press_edge(&prev_button_down, &last_button_change);
    bool joystick_active = (move.x != 0 || move.y != 0);
    bool has_input = joystick_active || button_pressed;

    if (game.power_mgr == ACTIVE) {
      // Any valid input resets the inactivity clock; otherwise check for 10 s
      // timeout
      if (has_input) {
        last_input_time = get_absolute_time();
      } else {
        int64_t inactive_ms =
            absolute_time_diff_us(last_input_time, get_absolute_time()) / 1000;
        if (inactive_ms >= IDLE_TIMEOUT_MS) {
          game.power_mgr = IDLE;
          game.screen_state = PAUSE;
          ssd1306_poweroff(&display);
          continue;
        }
      }

      // Advance and render one frame for the active screen
      switch (game.screen_state) {
      case START:
        start_frame(&display, &game, button_pressed);
        break;
      case PAUSE:
        pause_frame(&display, &game, move, button_pressed);
        break;
      case PLAY:
        play_frame(&display, &game, move, button_pressed);
        break;
      }
    }
    // IDLE Power Mode
    else if (game.power_mgr == IDLE) {
      // If there is an input, enter active mode
      if (has_input) {
        last_input_time = get_absolute_time();
        game.power_mgr = ACTIVE;
        ssd1306_poweron(&display);
        ssd1306_show(&display);
        continue;
      }

      // Enter SLEEP mode after 60s of inactivity
      int64_t inactive_ms =
          absolute_time_diff_us(last_input_time, get_absolute_time()) / 1000;
      if (inactive_ms >= SLEEP_TIMEOUT_MS) {
        game.power_mgr = SLEEP;
        continue;
      }

      // Gate unused clocks and sleep CPU for 40ms in between joystick and
      // button checks
      low_power_sleep_for_ms(40, NULL, false);
    }
    // SLEEP Power Mode
    else { // SLEEP
      // Put Pico into dormant mode until button is pressed
      enter_dormant_sleep(&display, &prev_button_down, &last_button_change,
                          &last_input_time);

      game.power_mgr = ACTIVE;
    }
  }
}

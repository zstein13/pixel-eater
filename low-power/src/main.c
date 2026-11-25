#include "game-lib/game.h"
#include "hardware/adc.h"
#include "hardware/gpio.h"
#include "hardware/i2c.h"
#include "ssd1306-lib/ssd1306.h"
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

// Pin Definitions
#define I2C_PORT PICO_DEFAULT_I2C
#define I2C_SDA PICO_DEFAULT_I2C_SDA_PIN
#define I2C_SCL PICO_DEFAULT_I2C_SCL_PIN
#define PAUSE_BUTTON_PIN 15
#define PICO_DEFAULT_LED_PIN 25

// Global Variables
bool DOWN = true;
bool RIGHT = true;

// When true, the game is running
bool START_SCREEN = true;
bool GAME = false;
bool PAUSE = false;
bool continue_game = true;
bool sleep = false;
bool SLEEP_MODE = false;
int SCORE = 0;

// Pixel Array
// Max of 10 dots on the screen
struct Dot dots[10];

// Fill the dots array with random dots
void fillDots() {
  for (int i = 0; i < 10; i++) {
    dots[i] = getRandomDot();
  }
}

// Initialize adc with the joystick pins
void init_joyStick() {
  adc_init();
  adc_gpio_init(JOYSTICK_X_PIN);
  adc_gpio_init(JOYSTICK_Y_PIN);
}

// Read the joystick input and output the direction the avatar should move
struct pixel readJoyStick() {
  // Direction struct
  struct pixel move = {0, 0};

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

void drawScore(ssd1306_t display) {
  char formatted_score[10];
  sprintf(formatted_score, "Score: %d", SCORE);
  ssd1306_draw_string(&display, 75, 1, 1, formatted_score);
}

// Draw the game screen with game name and score
void init_gameScreen(ssd1306_t display) {
  // Yellow area is first 16 pixels
  // Fill in yellow area
  // ssd1306_clear(&display);
  drawScore(display);

  ssd1306_draw_square(&display, 0, 14, 128, 2);
  ssd1306_draw_string(&display, 1, 1, 1, GAME_NAME);
}

void init_startScreen(ssd1306_t display) {
  ssd1306_clear(&display);
  ssd1306_draw_square(&display, 0, 15, 128, 2);
  ssd1306_draw_string(&display, 1, 0, 2, GAME_NAME);
  ssd1306_draw_string(&display, 1, 45, 1, "Press Button to Start");
  ssd1306_show(&display);
}

void init_pauseScreen(ssd1306_t display) {
  drawScore(display);
  ssd1306_draw_string(&display, 1, 0, 1, "Paused");
  ssd1306_draw_square(&display, 0, 15, 128, 2);

  ssd1306_draw_string(&display, 32, 25, 1, "Continue");
  ssd1306_draw_string(&display, 32, 50, 1, "Quit");
  ssd1306_draw_string(&display, 68, 50, 1, "Sleep");

  ssd1306_show(&display);
}

//
void handle_sleep(ssd1306_t *display) {
  if (SLEEP_MODE) {
    ssd1306_poweron(display);
    SLEEP_MODE = false;
  } else {
    ssd1306_poweroff(display);
    SLEEP_MODE = true;
  }
}

// Draw player avatar on the screen
void drawAvatar(ssd1306_t display, int x, int y) {
  ssd1306_draw_square(&display, x, y, SQUARE_SIZE, SQUARE_SIZE);
  ssd1306_show(&display);
  sleep_ms(25);
  ssd1306_clear(&display);
}

// Check if the square has eaten a dot on the screen
bool checkCollision(struct pixel avatar_center, struct Dot dot) {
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

// Increase the score
// Max score is 99 due to formatting
void increaseScore() {
  if (SCORE < 99) {
    SCORE++;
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

  // Turn on onboard LED as a power/activity indicator
  gpio_init(PICO_DEFAULT_LED_PIN);
  gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
  gpio_put(PICO_DEFAULT_LED_PIN, 1);

  // ADC Initialisation + Joystick pins
  // Conversion factor for the ADC
  init_joyStick();
  const float conversion_factor = 3.3f / (1 << 12);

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

  // Avatar starting position
  int x = AVATAR_START_X;
  int y = AVATAR_START_Y;

  struct pixel avatar_center = {x + SQUARE_SIZE / 2, y + SQUARE_SIZE / 2};

  bool down = true;
  bool right = true;

  // Game Loop
  while (true) {
    while (START_SCREEN) {
      init_startScreen(display);
      sleep_ms(50);
      // Start game if button is pressed
      if (!gpio_get(PAUSE_BUTTON_PIN)) {
        ssd1306_clear(&display);
        // Fill the dots array with random dots
        fillDots();
        GAME = true;
        START_SCREEN = false;
        sleep_ms(250);
      }
    }

    while (PAUSE) {
      init_pauseScreen(display);
      struct pixel move = readJoyStick();
      if (continue_game) {
        sleep_ms(25);
        ssd1306_clear(&display);
        ssd1306_draw_circle(&display, 20, 28, 2);
      }
      // } else {
      // ;
      // sleep_ms(25);
      // ssd1306_clear(&display);
      // ssd1306_draw_circle(&display, 20, 53, 2);
      // }
      // Select continue game
      if (move.y == -1) {
        continue_game = true;
      }
      // Select Quit
      else if (move.y == 1) {
        continue_game = false;
        sleep_ms(25);
        ssd1306_clear(&display);
        ssd1306_draw_circle(&display, 20, 53, 2);
      }
      // Select sleep
      else if (!continue_game && move.x == 1) {
        continue_game = false;
        sleep = true;
        sleep_ms(25);
        ssd1306_clear(&display);
        ssd1306_draw_circle(&display, 100, 53, 2);
      }
      // From sleep, select quit
      else if (!continue_game && move.x == -1) {
        sleep = false;
        sleep_ms(25);
        ssd1306_clear(&display);
        ssd1306_draw_circle(&display, 20, 53, 2);
      }

      // Continue game or quit game if button is pressed
      if (!gpio_get(PAUSE_BUTTON_PIN)) {
        ssd1306_clear(&display);
        // Select continue game
        if (continue_game) {
          GAME = true;
          PAUSE = false;
        }
        // Select sleep
        if (sleep) {
          handle_sleep(&display);
        }
        // Select quit
        else {
          SCORE = 0;
          START_SCREEN = true;
          PAUSE = false;
        }
        sleep_ms(250);
      }
    }

    // Game Loop
    while (GAME) {
      init_gameScreen(display);
      drawAvatar(display, x, y);

      // Get movement direction from joystick
      struct pixel move = readJoyStick();
      // Adjust the x and y position of the avatar
      x += move.x;
      y += move.y;

      // Check if the avatar is within the screen
      x = checkX(x, SQUARE_SIZE);
      y = checkY(y, SQUARE_SIZE);

      avatar_center.x = x + SQUARE_SIZE / 2;
      avatar_center.y = y + SQUARE_SIZE / 2;

      // Draw dots from dots array
      for (int i = 0; i < 10; i++) {
        // The dots move around the screen after 10 points
        if (SCORE >= 10) {
          dots[i] = moveDot(dots[i]);
        }
        ssd1306_draw_circle(&display, dots[i].x, dots[i].y, PIXEL_RADIUS);
        bool collision = checkCollision(avatar_center, dots[i]);
        // If there is a collision, increase the score and replace the dot
        // with a new one
        if (collision) {
          increaseScore();
          dots[i] = getRandomDot();
        }
      }
      // Pause game if button is pressed
      if (!gpio_get(PAUSE_BUTTON_PIN)) {
        PAUSE = true;
        GAME = false;
        sleep_ms(250);
      }
    }
  }
}

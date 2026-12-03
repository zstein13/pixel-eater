#include "game-lib/game.h"
#include "hardware/adc.h"
#include "hardware/gpio.h"
#include "hardware/i2c.h"
#include "hardware/sync.h"
#include "pico/time.h"
#include "power_mgr/power_mgr.h"
#include "replay/replay.h"
#include "ssd1306-lib/ssd1306.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

// Pin & Timing Definitions
#define I2C_PORT PICO_DEFAULT_I2C
#define I2C_SDA PICO_DEFAULT_I2C_SDA_PIN
#define I2C_SCL PICO_DEFAULT_I2C_SCL_PIN
#define PAUSE_BUTTON_PIN 15
#define PICO_DEFAULT_LED_PIN 25
#ifndef POWER_LATENCY_PROBE
#define POWER_LATENCY_PROBE 0
#endif
#define LATENCY_MARKER_PIN 14
#define BUTTON_DEBOUNCE_US 20000  // 20 ms contact-bounce lockout window
#define ACTIVE_FRAME_PERIOD_MS 33 // ~30 Hz update rate (>= 20 Hz required)

// Keep active game/board pins intact during pre-dormant low-leakage setup:
// I2C (GP4, GP5), wake button (GP15), Pico power/LED/VSYS pins (GP23, GP24,
// GP25, GP29), joystick ADC inputs (GP26, GP27), and optional GP14 probe.
#if POWER_LATENCY_PROBE
#define LATENCY_PROBE_EXCLUDE_MASK (1u << LATENCY_MARKER_PIN)
#else
#define LATENCY_PROBE_EXCLUDE_MASK 0u
#endif
#define LOW_LEAKAGE_EXCLUDE_MASK                                               \
  ((1u << I2C_SDA) | (1u << I2C_SCL) | (1u << PAUSE_BUTTON_PIN) |              \
   LATENCY_PROBE_EXCLUDE_MASK | (1u << 23u) | (1u << 24u) |                    \
   (1u << PICO_DEFAULT_LED_PIN) | (1u << JOYSTICK_Y_PIN) |                     \
   (1u << JOYSTICK_X_PIN) | (1u << 29u))

// Interrupt-driven debounced button state
static volatile bool g_button_irq_event = false;
static bool g_button_is_down = false;
static bool g_button_debounce_armed = false;
static absolute_time_t g_last_button_irq_time;

// Initialize ADC with the joystick pins
void init_joyStick(void) {
  adc_init();
  adc_gpio_init(JOYSTICK_X_PIN);
  adc_gpio_init(JOYSTICK_Y_PIN);
}

// Read the joystick input and output the direction the avatar should move
Pixel readJoyStick(void) {
  Pixel move = {0, 0};

  // Channel 0 = X axis, Channel 1 = Y axis (matches original hardware wiring)
  adc_select_input(0);
  uint adc_x_raw = adc_read();
  adc_select_input(1);
  uint adc_y_raw = adc_read();

  // X direction (deadband: 1500..2500)
  if (adc_x_raw < 1500) {
    move.x = -1;
  } else if (adc_x_raw > 2500) {
    move.x = 1;
  }

  // Y direction (deadband: 1500..2500)
  if (adc_y_raw < 1500) {
    move.y = 1;
  } else if (adc_y_raw > 2500) {
    move.y = -1;
  }

  return move;
}

// GPIO interrupt handler for GP15 with 20 ms timestamp debounce
static void button_gpio_irq_callback(uint gpio, uint32_t events) {
  (void)events;
  if (gpio != PAUSE_BUTTON_PIN) {
    return;
  }

  absolute_time_t now = get_absolute_time();
  if (g_button_debounce_armed &&
      absolute_time_diff_us(g_last_button_irq_time, now) < BUTTON_DEBOUNCE_US) {
    return;
  }

  bool pin_down = !gpio_get(PAUSE_BUTTON_PIN);
  if (pin_down != g_button_is_down) {
    g_button_is_down = pin_down;
    g_last_button_irq_time = now;
    g_button_debounce_armed = true;
    if (pin_down) {
      g_button_irq_event = true;
      __sev();
    }
  }
}

static void init_button_irq(void) {
  g_button_is_down = !gpio_get(PAUSE_BUTTON_PIN);
  g_button_debounce_armed = false;
  g_last_button_irq_time = nil_time;
  g_button_irq_event = false;
  gpio_set_irq_enabled_with_callback(
      PAUSE_BUTTON_PIN, GPIO_IRQ_EDGE_FALL | GPIO_IRQ_EDGE_RISE, true,
      button_gpio_irq_callback);
}

static bool consume_button_event(void) {
  uint32_t irq_state = save_and_disable_interrupts();
  bool pressed = g_button_irq_event;
  g_button_irq_event = false;
  restore_interrupts(irq_state);
  return pressed;
}

// Callback invoked by power_mgr after dormant mode restores system clocks
static void wake_restore_peripherals(void *ctx) {
  (void)ctx;
  init_joyStick();
  i2c_init(i2c_default, 400 * 1000);
  gpio_set_function(I2C_SDA, GPIO_FUNC_I2C);
  gpio_set_function(I2C_SCL, GPIO_FUNC_I2C);
  gpio_pull_up(I2C_SDA);
  gpio_pull_up(I2C_SCL);
  gpio_put(PICO_DEFAULT_LED_PIN, 0);
  init_button_irq();
}

// Format and draw the current score in the top-right header area
void drawScore(ssd1306_t *display, int score) {
  char formatted_score[12];
  snprintf(formatted_score, sizeof(formatted_score), "Score:%d", score);
  ssd1306_draw_string(display, 70, 1, 1, formatted_score);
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
void init_pauseScreen(ssd1306_t *display, const game_state_t *p) {
  drawScore(display, p->score);
  ssd1306_draw_string(display, 1, 0, 1, "Paused");
  ssd1306_draw_square(display, 0, 15, 128, 2);
  ssd1306_draw_string(display, 32, 25, 1, "Continue");
  ssd1306_draw_string(display, 32, 50, 1, "Quit");
  ssd1306_show(display);
}

// Draw player avatar on the screen
void drawAvatar(ssd1306_t *display, Pixel avatar) {
  ssd1306_draw_square(display, avatar.x, avatar.y, SQUARE_SIZE, SQUARE_SIZE);
}

// Draw the start screen only when dirty; transition START -> PLAY on button press
void start_frame(ssd1306_t *display, game_state_t *game, bool button_pressed) {
  if (game->display_dirty) {
    init_startScreen(display);
    game->display_dirty = false;
  }

  if (button_pressed) {
    ssd1306_clear(display);
    game->screen_state = PLAY;
    game->display_dirty = true;
  }
}

// Update pause selection and redraw only when dirty
void pause_frame(ssd1306_t *display, game_state_t *game, Pixel move,
                 bool button_pressed) {
  if (move.y == -1 && !game->pause_continue) {
    game->pause_continue = true;
    game->display_dirty = true;
  } else if (move.y == 1 && game->pause_continue) {
    game->pause_continue = false;
    game->display_dirty = true;
  }

  if (game->display_dirty) {
    ssd1306_clear(display);
    if (game->pause_continue) {
      ssd1306_draw_circle(display, 20, 28, 2);
    } else {
      ssd1306_draw_circle(display, 20, 53, 2);
    }
    init_pauseScreen(display, game);
    game->display_dirty = false;
  }

  if (button_pressed) {
    ssd1306_clear(display);
    if (game->pause_continue) {
      game->screen_state = PLAY;
      game->display_dirty = true;
    } else {
      quit_game(game);
    }
  }
}

// Run one active gameplay tick and push to OLED only when pixels change
void play_frame(ssd1306_t *display, game_state_t *game, Pixel move,
                bool button_pressed) {
  int old_x = game->pixelEater.x;
  int old_y = game->pixelEater.y;

  game->pixelEater.x = checkX(game->pixelEater.x + move.x, SQUARE_SIZE);
  game->pixelEater.y = checkY(game->pixelEater.y + move.y, SQUARE_SIZE);

  bool scene_changed = game->display_dirty || (game->pixelEater.x != old_x) ||
                       (game->pixelEater.y != old_y);

  Pixel avatar_center = {game->pixelEater.x + SQUARE_SIZE / 2,
                         game->pixelEater.y + SQUARE_SIZE / 2};

  for (int i = 0; i < MAX_DOTS; i++) {
    if (game->score >= 10) {
      game->dots[i] = moveDot(game->dots[i]);
      scene_changed = true;
    }
    if (checkCollision(avatar_center, game->dots[i])) {
      game->score = increaseScore(game->score);
      game->dots[i] = getRandomDot(&game->rng_state);
      scene_changed = true;
    }
  }

  if (scene_changed) {
    ssd1306_clear(display);
    init_gameScreen(display, game);
    for (int i = 0; i < MAX_DOTS; i++) {
      ssd1306_draw_circle(display, game->dots[i].x, game->dots[i].y,
                          PIXEL_RADIUS);
    }
    drawAvatar(display, game->pixelEater);
    ssd1306_show(display);
    game->display_dirty = false;
  }

  if (button_pressed) {
    ssd1306_clear(display);
    game->screen_state = PAUSE;
    game->display_dirty = true;
  }
}

// Render the active UI/game screen frame and handle screen-state transitions
static void render_screen_frame(ssd1306_t *display, game_state_t *game,
                                Pixel move, bool button_pressed) {
  switch (game->screen_state) {
  case START:
    start_frame(display, game, button_pressed);
    break;
  case PAUSE:
    pause_frame(display, game, move, button_pressed);
    break;
  case PLAY:
    play_frame(display, game, move, button_pressed);
    break;
  }
}

// Scan the I2C bus and return the address found (or 0 if none)
uint8_t scan_i2c(void) {
  uint8_t found_addr = 0;
  for (int addr = 0x08; addr < 0x78; ++addr) {
    uint8_t rxdata;
    int ret = i2c_read_blocking(i2c_default, addr, &rxdata, 1, false);
    if (ret >= 0) {
      found_addr = (uint8_t)addr;
    }
  }
  return found_addr;
}

int main(void) {
#if POWER_DIAG_LOG
  stdio_init_all();
#endif

  game_state_t game;
  game_state_init(&game, GAME_RNG_DEFAULT_SEED);

  // Use onboard LED only while waiting for I2C display discovery at boot; keep
  // it OFF afterward across all B0-B3 builds so it does not skew power data.
  gpio_init(PICO_DEFAULT_LED_PIN);
  gpio_set_dir(PICO_DEFAULT_LED_PIN, GPIO_OUT);
  gpio_put(PICO_DEFAULT_LED_PIN, 0);

  // ADC initialization
  init_joyStick();

  // Initialize button pin and interrupt-driven 20 ms debouncing
  gpio_init(PAUSE_BUTTON_PIN);
  gpio_set_dir(PAUSE_BUTTON_PIN, GPIO_IN);
  gpio_pull_up(PAUSE_BUTTON_PIN);
  init_button_irq();

#if POWER_LATENCY_PROBE
  gpio_init(LATENCY_MARKER_PIN);
  gpio_set_dir(LATENCY_MARKER_PIN, GPIO_OUT);
  gpio_put(LATENCY_MARKER_PIN, 0);
#endif

  // I2C initialization at 400 kHz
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
      gpio_put(PICO_DEFAULT_LED_PIN, 1);
      sleep_ms(250);
      gpio_put(PICO_DEFAULT_LED_PIN, 0);
      sleep_ms(1750);
    }
  }
  gpio_put(PICO_DEFAULT_LED_PIN, 0);

  // Initialize the display
  ssd1306_t display;
  display.external_vcc = false;
  ssd1306_init(&display, DISPLAY_WIDTH, DISPLAY_HEIGHT, oled_addr, i2c_default);
  ssd1306_clear(&display);

  // Initialize centralized power manager
  power_mgr_t pm;
  power_mgr_init(&pm, PAUSE_BUTTON_PIN, PICO_DEFAULT_LED_PIN,
                 LOW_LEAKAGE_EXCLUDE_MASK, &g_button_irq_event,
                 wake_restore_peripherals, NULL);

  // Initialize Experiment B deterministic input replay (no-op when disabled)
  replay_t replay;
  replay_init(&replay);

#if POWER_LATENCY_PROBE
  bool latency_marker_active = false;
#endif

  // Main non-blocking superloop
  while (true) {
    absolute_time_t tick_start = get_absolute_time();

    bool button_pressed = consume_button_event();
    Pixel move = {0, 0};
    if (pm.state != POWER_SLEEP) {
      move = readJoyStick();
    }
    replay_apply_input(&replay, pm.state, &move, &button_pressed);
    bool joystick_active = (move.x != 0 || move.y != 0);

    power_state_t prev_state = pm.state;
#if POWER_DIAG_LOG
    uint32_t prev_wake_count = pm.sleep_wake_count;
#endif

    // Delegate power transitions, sleep, and wake restoration to power_mgr
    bool skip_active_input =
        power_mgr_step(&pm, &game, &display, joystick_active, button_pressed);

    if (prev_state != POWER_ACTIVE && pm.state == POWER_ACTIVE) {
      // Woke from IDLE or SLEEP: render the restored frame once with neutral
      // inputs so the wake action is consumed cleanly.
#if POWER_LATENCY_PROBE
      gpio_put(LATENCY_MARKER_PIN, 1);
#endif
      render_screen_frame(&display, &game, (Pixel){0, 0}, false);
#if POWER_LATENCY_PROBE
      gpio_put(LATENCY_MARKER_PIN, 0);
      latency_marker_active = false;
#endif
#if POWER_DIAG_LOG
      if (pm.sleep_wake_count != prev_wake_count) {
        // Give USB CDC time to re-enumerate after dormant stdio_usb_init().
        sleep_ms(1000);
      }
      power_mgr_dump_log(&pm);
#endif
      replay_on_wake(&replay);
      continue;
    }

    if (prev_state == POWER_ACTIVE && pm.state == POWER_IDLE) {
#if !POWER_USE_OLED_GATING
      // Keep B0/B2 on-screen UI synced with paused game state while OLED stays on.
      render_screen_frame(&display, &game, (Pixel){0, 0}, false);
#endif
#if POWER_DIAG_LOG
      power_mgr_dump_log(&pm);
#endif
      continue;
    }

    if (skip_active_input) {
      continue;
    }

    // Advance active screen frame
#if POWER_LATENCY_PROBE
    if (!latency_marker_active && (joystick_active || button_pressed)) {
      gpio_put(LATENCY_MARKER_PIN, 1);
      latency_marker_active = true;
    }
#endif
    render_screen_frame(&display, &game, move, button_pressed);
#if POWER_LATENCY_PROBE
    if (latency_marker_active && !game.display_dirty) {
      gpio_put(LATENCY_MARKER_PIN, 0);
      latency_marker_active = false;
    }
#endif

    // Pace active loop at ~30 Hz; wait lightly for B2/B3 or stay awake for B0/B1
    absolute_time_t next_tick =
        delayed_by_ms(tick_start, ACTIVE_FRAME_PERIOD_MS);
#if POWER_USE_CPU_SLEEP
    while (!time_reached(next_tick) && !g_button_irq_event) {
      best_effort_wfe_or_timeout(next_tick);
    }
#else
    while (!time_reached(next_tick) && !g_button_irq_event) {
      tight_loop_contents();
    }
#endif
  }
}

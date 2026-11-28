/*
 * latency_probe.ino
 * Experiment C microsecond-resolution latency counter for Seeeduino V4.3 /
 * Arduino Uno (ATmega328P external interrupts INT0 and INT1, 4 us resolution).
 *
 * SAFETY WARNING:
 *   Set the Seeeduino V4.3 5V/3V3 slide switch to 3V3 BEFORE wiring directly
 *   to any Raspberry Pi Pico 3.3 V GPIO! Both pins use INPUT without pull-ups.
 *
 * Wiring:
 *   D2 (INT0) <-- Pico Experiment C timing marker GPIO (HIGH start -> LOW done)
 *   D3 (INT1) <-- Pico GP15 button node (optional; captures FALLING edge for
 *                 full button-press-to-OLED wake latency incl. ROSC startup)
 *   GND       <-- Pico GND (common ground)
 *
 * Serial commands (115200 baud):
 *   'r' -> Reset sample index and min/mean/max summary statistics
 *   's' -> Print current summary statistics immediately
 */

#include <Arduino.h>

static const uint8_t MARKER_PIN = 2; // INT0
static const uint8_t BUTTON_PIN = 3; // INT1
static const uint32_t REARM_LOCKOUT_US = 50000UL;     // 50 ms post-pulse lockout
static const uint32_t BUTTON_TIMEOUT_US = 2000000UL;  // 2.0 s max wake window

static volatile uint32_t g_marker_rise_us = 0;
static volatile uint32_t g_marker_fall_us = 0;
static volatile bool g_marker_high = false;
static volatile bool g_sample_ready = false;

static volatile uint32_t g_button_fall_us = 0;
static volatile bool g_have_button_edge = false;
static volatile uint32_t g_last_done_us = 0;
static volatile bool g_lockout_armed = false;

static uint32_t g_sample_idx = 0;
static uint32_t g_marker_min_us = UINT32_MAX;
static uint32_t g_marker_max_us = 0;
static uint64_t g_marker_sum_us = 0;

static uint32_t g_wake_count = 0;
static uint32_t g_wake_min_us = UINT32_MAX;
static uint32_t g_wake_max_us = 0;
static uint64_t g_wake_sum_us = 0;

static void isrMarkerChange(void) {
  uint32_t now_us = micros();
  bool high = (digitalRead(MARKER_PIN) == HIGH);

  if (high) {
    if (!g_marker_high && !g_sample_ready) {
      g_marker_rise_us = now_us;
      g_marker_high = true;
    }
  } else {
    if (g_marker_high) {
      g_marker_fall_us = now_us;
      g_marker_high = false;
      g_sample_ready = true;
      g_last_done_us = now_us;
      g_lockout_armed = true;
    }
  }
}

static void isrButtonFall(void) {
  uint32_t now_us = micros();
  if (g_lockout_armed && (uint32_t)(now_us - g_last_done_us) < REARM_LOCKOUT_US) {
    return;
  }
  if (!g_have_button_edge && !g_sample_ready) {
    g_button_fall_us = now_us;
    g_have_button_edge = true;
  }
}

static void resetStats(void) {
  noInterrupts();
  g_marker_high = false;
  g_sample_ready = false;
  g_have_button_edge = false;
  g_lockout_armed = false;
  interrupts();

  g_sample_idx = 0;
  g_marker_min_us = UINT32_MAX;
  g_marker_max_us = 0;
  g_marker_sum_us = 0;
  g_wake_count = 0;
  g_wake_min_us = UINT32_MAX;
  g_wake_max_us = 0;
  g_wake_sum_us = 0;
  Serial.println(F("# SUMMARY reset"));
}

static void printSummary(void) {
  Serial.print(F("# SUMMARY samples="));
  Serial.print(g_sample_idx);
  if (g_sample_idx > 0) {
    float mean_ms = ((float)g_marker_sum_us / (float)g_sample_idx) / 1000.0f;
    Serial.print(F(" marker_ms(min/mean/max)="));
    Serial.print((float)g_marker_min_us / 1000.0f, 3);
    Serial.print('/');
    Serial.print(mean_ms, 3);
    Serial.print('/');
    Serial.print((float)g_marker_max_us / 1000.0f, 3);
  }
  if (g_wake_count > 0) {
    float wake_mean_ms = ((float)g_wake_sum_us / (float)g_wake_count) / 1000.0f;
    Serial.print(F(" wake_samples="));
    Serial.print(g_wake_count);
    Serial.print(F(" button_to_done_ms(min/mean/max)="));
    Serial.print((float)g_wake_min_us / 1000.0f, 3);
    Serial.print('/');
    Serial.print(wake_mean_ms, 3);
    Serial.print('/');
    Serial.print((float)g_wake_max_us / 1000.0f, 3);
  }
  Serial.println();
}

void setup(void) {
  pinMode(MARKER_PIN, INPUT);
  pinMode(BUTTON_PIN, INPUT);

  Serial.begin(115200);
  while (!Serial) {
    ;
  }

  attachInterrupt(digitalPinToInterrupt(MARKER_PIN), isrMarkerChange, CHANGE);
  attachInterrupt(digitalPinToInterrupt(BUTTON_PIN), isrButtonFall, FALLING);

  Serial.println(F("# Experiment C Latency Probe (resolution=4 us, 'r'=reset, 's'=summary)"));
  Serial.println(F("sample,button_to_done_ms,marker_pulse_ms,button_to_done_us,marker_pulse_us"));
}

void loop(void) {
  while (Serial.available() > 0) {
    int ch = Serial.read();
    if (ch == 'r' || ch == 'R') {
      resetStats();
    } else if (ch == 's' || ch == 'S') {
      printSummary();
    }
  }

  // Expire stale GP15 edges if no marker completion follows within 2 s.
  noInterrupts();
  bool expire_btn = g_have_button_edge && !g_marker_high && !g_sample_ready &&
                    ((uint32_t)(micros() - g_button_fall_us) > BUTTON_TIMEOUT_US);
  if (expire_btn) {
    g_have_button_edge = false;
  }
  bool ready = g_sample_ready;
  uint32_t rise_us = g_marker_rise_us;
  uint32_t fall_us = g_marker_fall_us;
  bool have_btn = g_have_button_edge;
  uint32_t btn_us = g_button_fall_us;
  if (ready) {
    g_sample_ready = false;
    g_have_button_edge = false;
  }
  interrupts();

  if (!ready) {
    return;
  }

  uint32_t marker_pulse_us = fall_us - rise_us;
  uint32_t button_to_done_us = 0;
  if (have_btn) {
    uint32_t delta = fall_us - btn_us;
    if (delta <= BUTTON_TIMEOUT_US) {
      button_to_done_us = delta;
    }
  }

  g_sample_idx++;
  if (marker_pulse_us < g_marker_min_us) {
    g_marker_min_us = marker_pulse_us;
  }
  if (marker_pulse_us > g_marker_max_us) {
    g_marker_max_us = marker_pulse_us;
  }
  g_marker_sum_us += marker_pulse_us;

  if (button_to_done_us > 0) {
    g_wake_count++;
    if (button_to_done_us < g_wake_min_us) {
      g_wake_min_us = button_to_done_us;
    }
    if (button_to_done_us > g_wake_max_us) {
      g_wake_max_us = button_to_done_us;
    }
    g_wake_sum_us += button_to_done_us;
  }

  Serial.print(g_sample_idx);
  Serial.print(',');
  Serial.print((float)button_to_done_us / 1000.0f, 3);
  Serial.print(',');
  Serial.print((float)marker_pulse_us / 1000.0f, 3);
  Serial.print(',');
  Serial.print(button_to_done_us);
  Serial.print(',');
  Serial.println(marker_pulse_us);

  if ((g_sample_idx % 10UL) == 0UL) {
    printSummary();
  }
}

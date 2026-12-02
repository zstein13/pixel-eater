/*
 * wattmeter_logger.ino
 * 20 Hz CSV power logger for Seeeduino V4.3 + DFRobot Gravity I2C Digital
 * Wattmeter (SEN0291 / INA219), with automatic t0 detection and Experiment B
 * 480 s / 600 s cues (plus optional safe GP15 external wake pulse).
 *
 * Output CSV format (115200 baud):
 *   timestamp_ms,bus_voltage_mV,current_mA,power_mW
 *
 * Why shunt-derived current/power is used:
 *   DFRobot_INA219::getCurrent_mA() has 1 mA steps and getPower_mW() has 20 mW
 *   steps. Reading getShuntVoltage_mV() across the 0.010 ohm (R010) SEN0291
 *   shunt gives 10 uV (1.0 mA) current resolution and ~4.6 mW power resolution
 *   while supporting SHUNT_SCALE and zero-offset calibration.
 *
 * Serial commands:
 *   'r' -> Reset Experiment B t0 timer to current millis()
 *   'p' -> Pause / resume CSV output
 */

#include <DFRobot_INA219.h>
#include <Wire.h>

// Sampling and calibration configuration
#ifndef SAMPLE_PERIOD_MS
#define SAMPLE_PERIOD_MS 50UL        // 20 Hz sampling (within 10-20 Hz spec)
#endif
#ifndef SHUNT_OHMS
#define SHUNT_OHMS 0.010f            // SEN0291 R010 shunt resistor (ohms)
#endif
#ifndef SHUNT_SCALE
#define SHUNT_SCALE 1.000f           // Optional DMM calibration gain multiplier
#endif
#ifndef CURRENT_ZERO_OFFSET_MA
#define CURRENT_ZERO_OFFSET_MA 0.00f // Optional zero-current offset correction
#endif

// Experiment B timing & event markers
#define POWER_ON_THRESHOLD_MV 1500.0f // Vbus threshold detecting switch ON (t0)
#define POWER_OFF_THRESHOLD_MV 500.0f // Vbus hysteresis threshold for switch OFF
#define EXP_B_WAKE_MS 480000UL        // 480 s wake cue / optional trigger
#define EXP_B_END_MS 600000UL         // 600 s end-of-cycle cue
#ifndef LOG_EVENT_COMMENTS
#define LOG_EVENT_COMMENTS 1          // 1: emit '#' comment markers, 0: pure CSV
#endif

// Optional automated GP15 wake pulse at t0 + 480 s (DISABLED by default).
// SAFETY: Never drive 5 V directly into Pico GP15 (3.3 V)!
//   WAKE_TRIGGER_ACTIVE_HIGH = 1 -> Drives D4 HIGH for 50 ms into an NPN/MOSFET
//                                   base/gate that pulls GP15 to GND (safe at 5 V or 3.3 V).
//   WAKE_TRIGGER_ACTIVE_HIGH = 0 -> Open-drain OUTPUT LOW for 50 ms, then Hi-Z INPUT
//                                   (ONLY use if Seeeduino 5V/3V3 switch is set to 3V3!).
#ifndef ENABLE_WAKE_TRIGGER
#define ENABLE_WAKE_TRIGGER 1
#endif
#ifndef WAKE_TRIGGER_PIN
#define WAKE_TRIGGER_PIN 4
#endif
#ifndef WAKE_TRIGGER_ACTIVE_HIGH
#define WAKE_TRIGGER_ACTIVE_HIGH 0
#endif
#ifndef WAKE_PULSE_MS
#define WAKE_PULSE_MS 50UL
#endif

static const uint8_t kCandidateAddrs[] = {
    INA219_I2C_ADDRESS4, // 0x45 (DFRobot default: A0=1, A1=1)
    INA219_I2C_ADDRESS1, // 0x40 (A0=0, A1=0)
    INA219_I2C_ADDRESS2, // 0x41 (A0=1, A1=0)
    INA219_I2C_ADDRESS3, // 0x44 (A0=0, A1=1)
};

static DFRobot_INA219_IIC g_ina_pool[] = {
    DFRobot_INA219_IIC(&Wire, INA219_I2C_ADDRESS4),
    DFRobot_INA219_IIC(&Wire, INA219_I2C_ADDRESS1),
    DFRobot_INA219_IIC(&Wire, INA219_I2C_ADDRESS2),
    DFRobot_INA219_IIC(&Wire, INA219_I2C_ADDRESS3),
};

static DFRobot_INA219_IIC *g_ina = NULL;
static uint8_t g_detected_addr = 0;

static unsigned long g_next_sample_ms = 0;
static bool g_logging_paused = false;

static bool g_power_is_on = false;
static bool g_run_active = false;
static unsigned long g_run_start_ms = 0;
static bool g_wake_triggered = false;
static bool g_end_triggered = false;

static bool g_wake_pulse_active = false;
static unsigned long g_wake_pulse_end_ms = 0;
static unsigned long g_led_off_ms = 0;
static uint8_t g_end_blink_remaining = 0;
static unsigned long g_end_blink_next_ms = 0;
static bool g_end_blink_state = false;

static void setWakePinIdle(void) {
#if ENABLE_WAKE_TRIGGER
#if WAKE_TRIGGER_ACTIVE_HIGH
  pinMode(WAKE_TRIGGER_PIN, OUTPUT);
  digitalWrite(WAKE_TRIGGER_PIN, LOW);
#else
  digitalWrite(WAKE_TRIGGER_PIN, LOW);
  pinMode(WAKE_TRIGGER_PIN, INPUT);
#endif
#endif
}

static void startWakePulse(unsigned long now_ms) {
#if ENABLE_WAKE_TRIGGER
#if WAKE_TRIGGER_ACTIVE_HIGH
  digitalWrite(WAKE_TRIGGER_PIN, HIGH);
#else
  pinMode(WAKE_TRIGGER_PIN, OUTPUT);
  digitalWrite(WAKE_TRIGGER_PIN, LOW);
#endif
  g_wake_pulse_active = true;
  g_wake_pulse_end_ms = now_ms + WAKE_PULSE_MS;
#else
  (void)now_ms;
#endif
}

static bool initINA219(void) {
  const size_t count = sizeof(kCandidateAddrs) / sizeof(kCandidateAddrs[0]);
  for (size_t i = 0; i < count; i++) {
    if (g_ina_pool[i].begin()) {
      g_ina = &g_ina_pool[i];
      g_detected_addr = kCandidateAddrs[i];

      g_ina->setBRNG(DFRobot_INA219::eIna219BusVolRange_16V);
      g_ina->setPGA(DFRobot_INA219::eIna219PGABits_1);
      g_ina->setBADC(DFRobot_INA219::eIna219AdcBits_12,
                     DFRobot_INA219::eIna219AdcSample_8);
      g_ina->setSADC(DFRobot_INA219::eIna219AdcBits_12,
                     DFRobot_INA219::eIna219AdcSample_8);
      g_ina->setMode(DFRobot_INA219::eIna219SAndBVolCon);
      return true;
    }
  }
  return false;
}

static void handleSerialCommands(unsigned long now_ms) {
  while (Serial.available() > 0) {
    int ch = Serial.read();
    if (ch == 'r' || ch == 'R') {
      g_run_start_ms = now_ms;
      g_run_active = true;
      g_wake_triggered = false;
      g_end_triggered = false;
#if LOG_EVENT_COMMENTS
      Serial.print(F("# EVENT manual_reset t0_ms="));
      Serial.println(now_ms);
#endif
    } else if (ch == 'p' || ch == 'P') {
      g_logging_paused = !g_logging_paused;
#if LOG_EVENT_COMMENTS
      Serial.println(g_logging_paused ? F("# EVENT paused")
                                      : F("# EVENT resumed"));
#endif
    }
  }
}

static void serviceAuxOutputs(unsigned long now_ms) {
  if (g_wake_pulse_active &&
      (long)(now_ms - g_wake_pulse_end_ms) >= 0) {
    setWakePinIdle();
    g_wake_pulse_active = false;
  }

  if (g_end_blink_remaining > 0) {
    if ((long)(now_ms - g_end_blink_next_ms) >= 0) {
      g_end_blink_state = !g_end_blink_state;
      digitalWrite(LED_BUILTIN, g_end_blink_state ? HIGH : LOW);
      g_end_blink_next_ms = now_ms + 150UL;
      if (!g_end_blink_state) {
        g_end_blink_remaining--;
      }
    }
  } else if (g_led_off_ms != 0 && (long)(now_ms - g_led_off_ms) >= 0) {
    digitalWrite(LED_BUILTIN, LOW);
    g_led_off_ms = 0;
  }
}

static void updateExperimentTimeline(unsigned long now_ms, float bus_mV) {
  if (!g_power_is_on && bus_mV >= POWER_ON_THRESHOLD_MV) {
    g_power_is_on = true;
    g_run_active = true;
    g_run_start_ms = now_ms;
    g_wake_triggered = false;
    g_end_triggered = false;
#if LOG_EVENT_COMMENTS
    Serial.print(F("# EVENT power_on t0_ms="));
    Serial.println(now_ms);
#endif
  } else if (g_power_is_on && bus_mV <= POWER_OFF_THRESHOLD_MV) {
    g_power_is_on = false;
    g_run_active = false;
#if LOG_EVENT_COMMENTS
    Serial.print(F("# EVENT power_off timestamp_ms="));
    Serial.println(now_ms);
#endif
  }

  if (!g_run_active) {
    return;
  }

  unsigned long elapsed_ms = now_ms - g_run_start_ms;
  if (!g_wake_triggered && elapsed_ms >= EXP_B_WAKE_MS) {
    g_wake_triggered = true;
    digitalWrite(LED_BUILTIN, HIGH);
    g_led_off_ms = now_ms + 500UL;
    startWakePulse(now_ms);
#if LOG_EVENT_COMMENTS
    Serial.print(F("# EVENT exp_b_wake_480s timestamp_ms="));
    Serial.println(now_ms);
#endif
  }

  if (!g_end_triggered && elapsed_ms >= EXP_B_END_MS) {
    g_end_triggered = true;
    g_end_blink_remaining = 3;
    g_end_blink_state = false;
    g_end_blink_next_ms = now_ms;
#if LOG_EVENT_COMMENTS
    Serial.print(F("# EVENT exp_b_end_600s timestamp_ms="));
    Serial.println(now_ms);
#endif
  }
}

void setup(void) {
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, LOW);
  setWakePinIdle();

  Serial.begin(115200);
  while (!Serial) {
    ;
  }

  Wire.begin();
  while (!initINA219()) {
    Serial.println(F("# ERROR INA219 not found at 0x40/0x41/0x44/0x45"));
    delay(2000);
  }

  Serial.print(F("# SEN0291 addr=0x"));
  Serial.print(g_detected_addr, HEX);
  Serial.print(F(" shunt_ohm="));
  Serial.print(SHUNT_OHMS, 3);
  Serial.print(F(" scale="));
  Serial.print(SHUNT_SCALE, 4);
  Serial.print(F(" period_ms="));
  Serial.print(SAMPLE_PERIOD_MS);
  Serial.print(F(" wake_trigger="));
  Serial.println(ENABLE_WAKE_TRIGGER);
  Serial.println(F("timestamp_ms,bus_voltage_mV,current_mA,power_mW"));

  g_next_sample_ms = millis();
}

void loop(void) {
  unsigned long now_ms = millis();
  handleSerialCommands(now_ms);
  serviceAuxOutputs(now_ms);

  if ((long)(now_ms - g_next_sample_ms) < 0) {
    return;
  }

  if ((long)(now_ms - g_next_sample_ms) > (long)(SAMPLE_PERIOD_MS * 4UL)) {
    g_next_sample_ms = now_ms + SAMPLE_PERIOD_MS;
  } else {
    g_next_sample_ms += SAMPLE_PERIOD_MS;
  }

  float bus_voltage_mV = g_ina->getBusVoltage_V() * 1000.0f;
  float shunt_voltage_mV = g_ina->getShuntVoltage_mV();
  float current_mA =
      ((shunt_voltage_mV / SHUNT_OHMS) * SHUNT_SCALE) - CURRENT_ZERO_OFFSET_MA;
  float power_mW = (bus_voltage_mV * current_mA) / 1000.0f;

  updateExperimentTimeline(now_ms, bus_voltage_mV);

  if (!g_logging_paused) {
    Serial.print(now_ms);
    Serial.print(',');
    Serial.print(bus_voltage_mV, 1);
    Serial.print(',');
    Serial.print(current_mA, 2);
    Serial.print(',');
    Serial.println(power_mW, 2);
  }
}

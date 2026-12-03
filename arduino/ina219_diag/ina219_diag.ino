/*
 * ina219_diag.ino
 * Diagnostic and calibration helper for Seeeduino V4.3 + DFRobot Gravity
 * I2C Digital Wattmeter (SEN0291 / INA219).
 *
 * Usage:
 *   1. Connect Seeeduino Grove I2C port (A4=SDA, A5=SCL) to the SEN0291 I2C port.
 *   2. Wire Battery (+) -> SPST Switch -> IN+, IN- -> Pico VSYS, shared GND.
 *   3. Open Serial Monitor at 115200 baud to inspect detected I2C address,
 *      zero-current baseline (Switch OFF), shunt voltage drop, and calibration
 *      comparison against a series multimeter.
 */

#include <DFRobot_INA219.h>
#include <Wire.h>

// Standard DFRobot SEN0291 onboard shunt resistor marking is R010 (0.010 ohm).
static const float SHUNT_OHMS = 0.010f;
static const unsigned long PRINT_PERIOD_MS = 1000UL;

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

static void scanI2CBus(void) {
  Serial.println(F("=== I2C Bus Scan (0x03..0x77) ==="));
  int found = 0;
  for (uint8_t addr = 0x03; addr <= 0x77; addr++) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      Serial.print(F("  Found device at 0x"));
      if (addr < 16) {
        Serial.print('0');
      }
      Serial.print(addr, HEX);
      if (addr == 0x40 || addr == 0x41 || addr == 0x44 || addr == 0x45) {
        Serial.print(F("  <-- INA219 candidate"));
      }
      Serial.println();
      found++;
    }
  }
  if (found == 0) {
    Serial.println(F("  No I2C devices detected. Check Grove cable & power."));
  }
  Serial.println(F("================================="));
}

static bool initDetectedINA219(void) {
  const size_t count = sizeof(kCandidateAddrs) / sizeof(kCandidateAddrs[0]);
  for (size_t i = 0; i < count; i++) {
    if (g_ina_pool[i].begin()) {
      g_ina = &g_ina_pool[i];
      g_detected_addr = kCandidateAddrs[i];

      // Configure 16 V bus range, +/-40 mV shunt range (4000 mA max on 0.010 ohm,
      // 10 uV = 1.0 mA resolution), and 12-bit 8-sample hardware averaging.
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

void setup(void) {
  Serial.begin(115200);
  while (!Serial) {
    ;
  }

  Wire.begin();
  Serial.println();
  Serial.println(F("SEN0291 (INA219) Diagnostic & Calibration Check"));
  scanI2CBus();

  while (!initDetectedINA219()) {
    Serial.println(F("ERROR: INA219 not found at 0x40/0x41/0x44/0x45. Retrying..."));
    delay(2000);
    scanI2CBus();
  }

  Serial.print(F("Initialized INA219 at 0x"));
  Serial.print(g_detected_addr, HEX);
  Serial.print(F(" | R_shunt="));
  Serial.print(SHUNT_OHMS, 3);
  Serial.println(F(" ohm | PGA=+/-40mV | BRNG=16V | ADC=12bit x8 avg"));
  Serial.println(F("Columns: bus_mV | shunt_drop_mV | shunt_current_mA | lib_current_mA | calc_power_mW"));
}

void loop(void) {
  static unsigned long last_print_ms = 0;
  unsigned long now_ms = millis();
  if (now_ms - last_print_ms < PRINT_PERIOD_MS) {
    return;
  }
  last_print_ms = now_ms;

  float bus_mV = g_ina->getBusVoltage_V() * 1000.0f;
  float shunt_mV = g_ina->getShuntVoltage_mV();
  float shunt_current_mA = shunt_mV / SHUNT_OHMS;
  float lib_current_mA = g_ina->getCurrent_mA();
  float calc_power_mW = (bus_mV * shunt_current_mA) / 1000.0f;

  Serial.print(F("bus="));
  Serial.print(bus_mV, 1);
  Serial.print(F(" mV | shunt_drop="));
  Serial.print(shunt_mV, 3);
  Serial.print(F(" mV | I_shunt="));
  Serial.print(shunt_current_mA, 2);
  Serial.print(F(" mA | I_lib="));
  Serial.print(lib_current_mA, 1);
  Serial.print(F(" mA | P_calc="));
  Serial.print(calc_power_mW, 2);
  Serial.println(F(" mW"));
}

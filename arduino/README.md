# Arduino Measurement Rig Sketches (`arduino/`)

Sketches for the **Seeeduino V4.3** (`ATmega328P`, `arduino:avr:uno`) and **DFRobot Gravity I2C Digital Wattmeter (`SEN0291` / `INA219`)** used in the Pixel Eater low-power evaluation.

## Sketches

- **[`ina219_diag/ina219_diag.ino`](ina219_diag/ina219_diag.ino):** Scans the I²C bus (`0x03..0x77`), auto-detects the `SEN0291` address (`0x45`/`0x40`/`0x41`/`0x44`), and prints 1 Hz `bus_mV`, `shunt_drop_mV`, `I_shunt`, `I_lib`, and `P_calc` diagnostics for wiring, zero-current, and DMM calibration checks.
- **[`wattmeter_logger/wattmeter_logger.ino`](wattmeter_logger/wattmeter_logger.ino):** Streams `20 Hz` (`50 ms`) CSV rows (`timestamp_ms,bus_voltage_mV,current_mA,power_mW`) at `115200` baud using `getShuntVoltage_mV() / 0.100 ohm` (`0.1 mA` / `~0.45 mW` resolution). Automatically detects `t0` when `Vbus >= 1500 mV` (battery switch `ON`) and emits Experiment B cues at `t0 + 480 s` (`LED_BUILTIN` + optional safe wake trigger) and `t0 + 600 s`.
- **[`latency_probe/latency_probe.ino`](latency_probe/latency_probe.ino):** Optional Experiment C `4 us`-resolution interrupt counter (`D2` / `INT0` on Pico timing marker, `D3` / `INT1` on `GP15`) for measuring wake (`<= 500 ms`) and input (`<= 100 ms`) latencies with running `min/mean/max` summaries.

---

## Wiring & Hardware Safety

### 1. Inline Power Measurement (`ina219_diag` & `wattmeter_logger`)

```text
[ 3xAA Battery (+) ] ──► [ SPST Off Switch ] ──► [ SEN0291 IN+ ]
                                                 [ SEN0291 IN- ] ──► [ Pico VSYS (Pin 39) ]
[ 3xAA Battery (-) ] ──────────────────────────► [ Shared GND ]  ◄── [ Pico GND + SEN0291 GND + Seeeduino GND ]

[ Seeeduino V4.3 Grove I2C (A4=SDA, A5=SCL) ] ──► [ SEN0291 I2C Port ] (Seeeduino powered via Mac USB)
```

> [!IMPORTANT]
> Keep Pico USB unplugged during all battery power runs. When the SPST switch is `OFF`, `Vbus` drops to `~0 mV` and current should read `0.0 mA`.

### 2. Seeeduino V4.3 `5V` / `3V3` Slide Switch Safety

- **`ina219_diag` & `wattmeter_logger` (I²C-only, `ENABLE_WAKE_TRIGGER 0`):** Safe at either `5V` or `3V3` on the Seeeduino slide switch.
- **`latency_probe` (`D2`, `D3`) or direct `GP15` wake wiring:** Set the Seeeduino V4.3 slide switch to **`3V3`** before connecting any Seeeduino digital pin to a Pico GPIO.
- **Automated `GP15` wake trigger (`ENABLE_WAKE_TRIGGER 1` in `wattmeter_logger`):**
  - **Recommended (`WAKE_TRIGGER_ACTIVE_HIGH 1`, works at `5V` or `3V3`):** Wire `D4` through a `1 kOhm` resistor to the base of an NPN transistor (`2N2222`/`2N3904`) with emitter to `GND` and collector to `GP15` (pulls `GP15` to `GND` without applying voltage to the Pico).
  - **Direct open-drain (`WAKE_TRIGGER_ACTIVE_HIGH 0`):** Only use when the Seeeduino slide switch is set to **`3V3`**.

---

## Hardware & Sensor Inspection Checklist

Before logging experimental data, record these values for your final report:

1. **Seeeduino V4.3:** Confirm `5V`/`3V3` slide switch position and macOS USB port (`/dev/cu.usbserial-*` or `/dev/cu.usbmodem*`).
2. **SEN0291 Wattmeter:** Note `A0`/`A1` DIP switch position (or detected address from `ina219_diag`), verify the SMD shunt marking (`R100` = `0.100 ohm`), confirm `0.0 mA` when the battery switch is `OFF`, and note `shunt_drop_mV` under active load (and optional series DMM comparison to tune `SHUNT_SCALE`).
3. **Sleep noise floor:** Observe `ina219_diag` while `B3` is in `SLEEP`; confirm whether `0.1 mA` shunt steps and `12-bit x 8` averaging (`20 Hz`) are steady or need higher averaging (`eIna219AdcSample_16` / `32`).

---

## Building & Uploading

### Prerequisite Library
Install **`DFRobot_INA219`** (`1.0.0`) in Arduino IDE (Library Manager → `DFRobot_INA219`).

### Using `arduino-cli` (Bundled with Arduino IDE on macOS)

```zsh
CLI="/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli"

"$CLI" compile --fqbn arduino:avr:uno --warnings all arduino/ina219_diag
"$CLI" compile --fqbn arduino:avr:uno --warnings all arduino/wattmeter_logger
"$CLI" compile --fqbn arduino:avr:uno --warnings all arduino/latency_probe

# Upload example (auto-detects Seeeduino port, or set PORT=/dev/cu.usbserial-10):
PORT=(/dev/cu.usbserial-*(N) /dev/cu.usbmodem*(N))
PORT="${PORT[1]:?No /dev/cu.usbserial-* or /dev/cu.usbmodem* device found}"
"$CLI" upload -p "$PORT" --fqbn arduino:avr:uno arduino/wattmeter_logger
```

### Capturing Serial CSV Output to `data/`

Using Arduino IDE Serial Monitor (`115200` baud) or directly from zsh (with `stty`):

```zsh
mkdir -p data
PORT=(/dev/cu.usbserial-*(N) /dev/cu.usbmodem*(N))
PORT="${PORT[1]:?No /dev/cu.usbserial-* or /dev/cu.usbmodem* device found}"
stty -f "$PORT" 115200 cs8 -cstopb -parenb raw -echo
cat "$PORT" | tee data/run_raw.csv
```
*(Press `Ctrl+C` to stop capture when finished.)*

# Pixel Eater — Low-Power Raspberry Pi Pico Handheld Console

**ENPM 818L Final Project (Low Power Design)** • **Author:** Zachary Steinberg • **Instructor:** Dr. Hassan Salmani

*Pixel Eater* extends an existing USB-powered Raspberry Pi Pico arcade game (`original/code/`) into a standalone `3×AA` battery-powered handheld console with explicit power-state management (`POWER_ACTIVE`, `POWER_IDLE`, `POWER_SLEEP`, and physical `SPST` `OFF`). Using a centralized power-management FSM (`power_mgr`), dirty-flag 30 Hz OLED updates, interrupt-driven 20 ms button debouncing, `SSD1306` display gating (`0xAE`/`0xAF`), 40 ms light sleep, and `RP2040` `ROSC` dormant mode with `GP15` wake, the combined `B3` build cuts inactive power by **95.9%** (`4.66 mW` vs. `114.49 mW`) and 10-minute usage-cycle energy by **53.9%** (`31.80 J` vs. `68.99 J`) while preserving full game state in RAM and waking in `<= 57.71 ms`.

---

## Table of Contents

1. [Deliverables and Repository Map](#deliverables-and-repository-map)
2. [SDK, Toolchain Versions, and Dependencies](#sdk-toolchain-versions-and-dependencies)
3. [Hardware Documentation](#hardware-documentation)
4. [Firmware Architecture, State Machine, and Build Variants](#firmware-architecture-state-machine-and-build-variants)
5. [Building and Flashing](#building-and-flashing)
6. [Reproduction Steps](#reproduction-steps)
7. [Verified Results and Demonstration Checklist](#verified-results-and-demonstration-checklist)

---

## Deliverables and Repository Map

This repository maps directly to every item in the **Required submission package** of [`Zachary_Steinberg_Final_Project_Assignment.docx`](Zachary_Steinberg_Final_Project_Assignment.docx):

| Deliverable Item | Repository Location | Contents Included |
|---|---|---|
| **Source and build files (Original archive)** | [`original/code/`](original/code/) & [`original/ENPM615 Final Project Report.pdf`](original/ENPM615%20Final%20Project%20Report.pdf) | Untouched ENPM 615 baseline firmware (`final_project.c`, `CMakeLists.txt`, `game-lib/`, `ssd1306-lib/`) matching git branch `main` (`f06f3b9`). |
| **Source and build files (`B0`–`B3` & rig)** | [`low-power/`](low-power/) (branch `low-power`) & [`arduino/`](arduino/README.md) | Modular C11/CMake firmware (`-DPOWER_BUILD=0\|1\|2\|3`, `-DPOWER_DIAG_LOG`, `-DPOWER_REPLAY_MODE`, `-DPOWER_LATENCY_PROBE`, plus instructions for separate `build-b0/`–`build-b3/` builds) and Seeeduino sketches (`ina219_diag.ino`, `wattmeter_logger.ino`, `latency_probe.ino`). |
| **Hardware documentation** | [Hardware Documentation](#hardware-documentation) & [`figures/pixel_eater_pinout_diagram.png`](figures/pixel_eater_pinout_diagram.png) | Component list, board/display IDs, supply ratings, `SPST` off-switch placement, 40-pin Pico GPIO map, and wiring/measurement boundary diagrams ([`.svg`](figures/pixel_eater_pinout_diagram.svg)). |
| **Raw evidence & scripts** | [`data/`](data/), [`scripts/`](scripts/), & [`analysis_report.md`](analysis_report.md) | Calibration notes (`data/rig_calibration/`), `33` steady-state CSVs (`data/steady_state/`), Experiment A RAM state-duration & recovery logs (`data/exp_a/`), `12` Experiment B 600 s CSVs with `timestamp_ms,bus_voltage_mV,current_mA,power_mW` (`data/exp_b/`), Experiment C `4 us` latency & droop CSVs (`data/exp_c/`), failure/anomaly records (`B0`/`B1` missed 480 s wakes & steady-state trimming audit in [`analysis_report.md`](analysis_report.md)), capture script [`scripts/capture_csv.py`](scripts/capture_csv.py), and processing script [`scripts/analyze_data.py`](scripts/analyze_data.py). |
| **Results figures** | [`figures/`](figures/) | State power comparison (`steady_state_power_comparison.png`), `B0`–`B3` cycle energy & savings (`exp_b_cycle_energy_and_savings.png`), representative 600 s timeline (`exp_b_power_timeline_overlay.png`), wake/input latency & droop (`exp_c_latency_and_droop.png`), and FSM diagram (`pixel_eater_state_machine_diagram.png`). |
| **Demonstration** | [Demonstration Checklist](#verified-results-and-demonstration-checklist) | Standalone battery-only `B3` firmware (`-DPOWER_BUILD=3 -DPOWER_DIAG_LOG=0 -DPOWER_REPLAY_MODE=0 -DPOWER_LATENCY_PROBE=0`) demonstrating gameplay, 10 s `Idle`, 60 s `Sleep`, `GP15` wake with preserved RAM state, `SPST` physical `Off`, and USB-free battery operation. |

---

## SDK, Toolchain Versions, and Dependencies

### 1. Raspberry Pi Pico Firmware (`low-power/` & `original/code/`)
- **Target Board & MCU:** `PICO_BOARD=pico` — Raspberry Pi Pico (`RP2040`, dual-core ARM Cortex-M0+, C11 / C++17)
- **Pico C/C++ SDK:** **`2.3.1`** (links `pico_stdlib`, `pico_low_power`, `hardware_i2c`, `hardware_adc`, `hardware_gpio`, `hardware_sync`, `hardware_timer`)
- **Compiler Toolchain:** **ARM GNU Toolchain `15_2_Rel1`** (`arm-none-eabi-gcc 15.2.1`, build `arm-15.86`)
- **Build & Flash Tools:** **CMake** `>= 3.13` (tested with **`4.3.4`**; [`low-power/CMakeLists.txt`](low-power/CMakeLists.txt) sets `CMAKE_POLICY_VERSION_MINIMUM=3.5` for CMake 3.31+ compatibility), **Ninja** (`1.13.2`), and **`picotool` `2.3.1`** (installed via the VS Code Raspberry Pi Pico extension under `~/.pico-sdk/`)

### 2. Arduino Measurement Rig (`arduino/`)
- **Target Board:** **Seeeduino V4.3** (`ATmega328P`, FQBN `arduino:avr:uno`)
- **Tooling:** Arduino IDE or `arduino-cli` with the `arduino:avr` board core
- **Required Library:** **`DFRobot_INA219` (`1.0.0`)** — install via Arduino IDE Library Manager (`DFRobot_INA219`) or:
  ```zsh
  CLI="/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli"
  "$CLI" lib install "DFRobot_INA219@1.0.0"
  ```

### 3. Host Data Capture, Analysis & Diagrams (`scripts/`)
- **Python 3** (tested on Python **`3.14.4`**):
  - [`scripts/capture_csv.py`](scripts/capture_csv.py): Python standard library only (`termios`, `select`; macOS POSIX serial)
  - [`scripts/analyze_data.py`](scripts/analyze_data.py): Requires **`numpy`** (`2.4.2`) and **`matplotlib`** (`3.10.8`):
    ```zsh
    python3 -m pip install numpy matplotlib
    ```
  - [`scripts/generate_pinout_diagram.py`](scripts/generate_pinout_diagram.py) & [`scripts/generate_state_machine_diagram.py`](scripts/generate_state_machine_diagram.py): Python standard library + **`rsvg-convert`** (`librsvg`) for PNG rasterization (`brew install librsvg` on macOS)

---

## Hardware Documentation

### Component List, Board/Display IDs & Supply Ratings

| Subsystem | Part / Board ID | Electrical & Power Notes |
|---|---|---|
| **MCU Board** | **Raspberry Pi Pico** (`RP2040`, `PICO_BOARD=pico`) | Dual-core Cortex-M0+. Onboard **`RT6150B`** buck-boost regulator (`Pin 39 VSYS` `1.8–5.5 V` in → `Pin 36 3V3(OUT)` `3.3 V` out; accounts for ~`0.95 mA` bare dormant regulator quiescent draw). Onboard green **`GP25` LED** is kept **OFF** after boot I²C scan across all `B0`–`B3` builds. |
| **OLED Display** | **SSD1306 `128×64` I²C OLED** (two-color: rows `0–15` yellow, rows `16–63` blue) | Powered at **`3.3 V`** from Pico `Pin 36 (3V3 OUT)`. Driven over `I2C0` at `400 kHz` (`GP4`/`GP5` with internal `gpio_pull_up()` + module pull-ups; auto-scanned `0x3C` or `0x3D`; internal charge pump `external_vcc = false`). Software gated via `0xAE`/`0xAF` (`~2.3–2.5 mA` pixel/charge-pump savings; controller logic remains on `3V3`). |
| **Analog Joystick** | **HiLetGo 2-Axis Analog Joystick** | Supplied continuously at **`3.3 V`** from `Pin 36 (3V3 OUT)` (potentiometer voltage dividers stay biased in `SLEEP`). `12-bit` ADC (`0..4095`), resting deadband `1500..2500`. `SW` switch pin is wired to `GP16` (unused in firmware). |
| **Push Button** | **Momentary Tactile Push Button** | Active-low between `GP15` (`Pin 20`) and `GND` (`Pin 18`), using RP2040 internal `gpio_pull_up`. Hardware-debounced in `20 ms` IRQ (`BUTTON_DEBOUNCE_US = 20000`) and used as `ROSC` dormant wake pin. |
| **Portable Power & Off Switch** | **`3×AA` Alkaline Holder + Inline `SPST` Mechanical Switch** | `3×AA` nominal **`~4.5 V`**, `2500 mAh` (`11.25 Wh` nominal; `9.562 Wh` usable at `0.85` derate). Observed loaded `V_bus` across all Experiment B runs: `4.217–4.693 V` (`>2.4 V` above `RP2040` `1.80 V` min). `SPST` switch is wired in series **upstream** of `SEN0291 IN+` / `VSYS`, disconnecting all handheld loads (`< 1.00 mA` / below instrument resolution in `Off`). |
| **Power Wattmeter (Test Rig)** | **DFRobot Gravity I2C Digital Wattmeter (`SEN0291` / `INA219`)** | Detected address **`0x45`** (DIP `A0=1, A1=1`), physical shunt **`R010` (`0.010 Ω`)**, `BRNG = 16 V`, `PGA = ±40 mV`, `12-bit × 8` ADC averaging, `20 Hz` (`50 ms`) sampling, **`1.00 mA/LSB`** (`~4.66 mW` steps), max active shunt drop `0.280 mV` (`0.006%` of `VSYS`), raw `-1.00 mA` (`1 LSB`) offset in `Off`. |
| **Logger / Probe MCU (Test Rig)** | **Seeeduino V4.3** (`ATmega328P`) | Powered via Mac USB (`115200` baud) outside the DUT boundary. Reads `SEN0291` over Grove I²C (`A4=SDA, A5=SCL`) and optionally runs Experiment C `4 us` latency counters (`D2`/`D3`). |

### Complete Pico GPIO & Power Pin Map

| Pico Pin | Signal / Net | Direction / Function | Connected Component |
|---|---|---|---|
| **Pin 39 (`VSYS`)** | `+4.5 V` Switched Battery Input | Power In | `3×AA (+)` → `SPST` Off Switch → `SEN0291 IN+` → `SEN0291 IN-` → `VSYS` |
| **Pin 40 (`VBUS`)** | USB `5 V` Input | Power (Disconnected) | **Unplugged** during all battery, power, and endurance tests |
| **Pin 36 (`3V3 OUT`)** | `3.3 V` Regulated Rail | Power Out (`RT6150B`) | `SSD1306 OLED VCC` + `HiLetGo Joystick VCC` |
| **Pins 3, 18, 23, 38** | `GND` | Ground Return | Common bus: `3×AA (-)`, `OLED GND`, `Joystick GND`, `Button`, `SEN0291 GND`, `Seeeduino GND` |
| **Pin 6 (`GP4`)** | `I2C0 SDA` | Bidirectional I²C (`400 kHz`) | `SSD1306 OLED SDA` (internal pull-up enabled + module pull-up) |
| **Pin 7 (`GP5`)** | `I2C0 SCL` | I²C Clock (`400 kHz`) | `SSD1306 OLED SCL` (internal pull-up enabled + module pull-up) |
| **Pin 20 (`GP15`)** | `PAUSE_BUTTON_PIN` | Input (`Pull-Up`, Active-Low) | Tactile Push Button (to `Pin 18 GND`); optional `D3`/`D4` tap in Exp B/C |
| **Pin 21 (`GP16`)** | Joystick `SW` | Unused | Wired to Joystick `SW` (excluded/unused in firmware) |
| **Pin 31 (`GP26` / `ADC0`)** | `JOYSTICK_Y_PIN` (`game.h`) | Analog In (`0..3.3 V`) | Joystick axis (`readJoyStick()` maps `ADC0` → `move.x`, hardware-verified)* |
| **Pin 32 (`GP27` / `ADC1`)** | `JOYSTICK_X_PIN` (`game.h`) | Analog In (`0..3.3 V`) | Joystick axis (`readJoyStick()` maps `ADC1` → `move.y`, hardware-verified)* |
| **Pin 19 (`GP14`)** | `LATENCY_MARKER_PIN` | Output (Opt-In Exp C Only) | Optional `Seeeduino D2 (INT0)` when `-DPOWER_LATENCY_PROBE=1` (off by default) |
| **Onboard `GP25`** | `PICO_DEFAULT_LED_PIN` | Output | Blinks only if OLED I²C scan fails at boot; forced `0` across all `B0`–`B3` runs |

*\*Note on Joystick Mapping:* [`low-power/src/game-lib/game.h`](low-power/src/game-lib/game.h#L15-L16) defines `JOYSTICK_X_PIN=27` and `JOYSTICK_Y_PIN=26`, while [`readJoyStick()`](low-power/src/main.c#L56-L80) reads `ADC0` (`GP26`) for `move.x` and `ADC1` (`GP27`) for `move.y`. Both pins are initialized as ADC inputs, and physical axis directions were verified on hardware.

### Wiring, Off-Switch Placement & Measurement Connection Diagram

```text
  [3xAA Pack (~4.5 V)]
    (+) ──► [SPST Mechanical Off Switch] ──► [SEN0291 IN+]
                                             [SEN0291 IN-] ──► [Pico Pin 39 (VSYS)]  <== Measured DUT Boundary
    (-) ─────────────────────────────────────────────────────► [Common GND] (Pico Pins 3/18/23/38 + SEN0291 + Seeeduino)

  [Pico Pin 36 (3V3 OUT)] ──┬──► [SSD1306 OLED VCC]   (GP4=SDA, GP5=SCL @ 400 kHz I2C0)
                            └──► [HiLetGo Joystick VCC] (GP26/ADC0, GP27/ADC1; GP16 SW unused)
  [Pico Pin 20 (GP15)]    ◄────► [Push Button] ──► [GND (Pin 18)]

  [Seeeduino V4.3 (Mac USB 115200 baud)]
    ├── Grove I2C (A4=SDA, A5=SCL, VCC, GND) ──► [SEN0291 I2C Port (0x45)]
    ├── Optional Exp B Wake (D4):  NPN 2N2222/2N3904 open-drain pull-down to GP15 (or D4 direct ONLY at 3V3)
    └── Optional Exp C Probe (3V3 ONLY!): D2 (INT0) ◄── Pico GP14 (Pin 19)  |  D3 (INT1) ◄── Pico GP15 (Pin 20)
```

> [!CAUTION]
> **Hardware Safety Rules:**
> 1. **Never connect Pico USB (`VBUS`) while battery power is switched ON.** Turn the `SPST` switch **OFF** before plugging USB into the Pico to flash, and unplug Pico USB (and SWD) before every battery power/wake run.
> 2. **Set the Seeeduino V4.3 `5V / 3V3` slide switch to `3V3`** before connecting any Seeeduino digital pin (`D2`, `D3`, or direct `D4`) to Pico `3.3 V` GPIOs (`GP14`/`GP15`).

![Pixel Eater System Wiring & Pinout Diagram](figures/pixel_eater_pinout_diagram.png)
*(Vector source: [`figures/pixel_eater_pinout_diagram.svg`](figures/pixel_eater_pinout_diagram.svg))*

---

## Firmware Architecture, State Machine, and Build Variants

### Firmware Layout (`low-power/src/`)

- [`main.c`](low-power/src/main.c): Hardware initialization (`I2C0`, `ADC0/1`, `GP15` IRQ with 20 ms debounce), dirty-flag frame rendering (`start_frame`, `pause_frame`, `play_frame`), optional `GP14` latency marker, and `30 Hz` (`33 ms`) non-blocking superloop (`best_effort_wfe_or_timeout` in `B2`/`B3`, `tight_loop_contents` in `B0`/`B1`).
- [`power_mgr/`](low-power/src/power_mgr/power_mgr.h): Centralized `POWER_ACTIVE` / `POWER_IDLE` / `POWER_SLEEP` state machine, `B0`–`B3` compile-time policies, `10 s` / `60 s` inactivity timers, held-button guard, `save_and_disable_interrupts()` sleep-entry race check (`POWER_CAUSE_SLEEP_RACE_ABORT`), pre-dormant low-leakage GPIO mask, `dwell_us[]` accumulators, and 64-entry RAM transition ring buffer (`log[]`).
- [`replay/`](low-power/src/replay/replay.h): Opt-in (`-DPOWER_REPLAY_MODE=1`) deterministic Experiment B input replay (`0–120 s` boot-anchored active gameplay, `120–480 s` silent awaiting external `GP15` wake, `480–600 s` wake-anchored active replay).
- [`game-lib/`](low-power/src/game-lib/game.h): Encapsulated `game_state_t` (`screen_state`, `score`, `pixelEater`, `dots[10]`, `pause_continue`, `rng_state`, `display_dirty`) and deterministic `xorshift32` dot spawning (`dots.c`, `game.c`).
- [`ssd1306-lib/`](low-power/src/ssd1306-lib/ssd1306.h): `SSD1306` I²C OLED driver providing `ssd1306_poweroff()` (`0xAE`), `ssd1306_poweron()` (`0xAF`), and 1024-byte `ssd1306_show()` transfers (`~26.2 ms` at `400 kHz`).

### State Machine Summary

- **`POWER_ACTIVE`**: Normal `30 Hz` gameplay/menus; updates OLED only when `display_dirty` or scene changes. Exits to `POWER_IDLE` after **`10 s ± 1 s`** without valid input (`IDLE_TIMEOUT_MS = 10000`).
- **`POWER_IDLE`**: Pauses `PLAY` → `PAUSE` in RAM, stops animation, turns OLED off via `0xAE` (`B1`/`B3`), and sleeps CPU in `40 ms` slices via `low_power_sleep_for_ms(40)` (`B2`/`B3`; `tight_loop_contents` in `B0`/`B1`). Valid joystick movement outside `1500..2500` or debounced `GP15` press returns to `POWER_ACTIVE`; **`60 s ± 1 s`** total inactivity from last valid input (`SLEEP_TIMEOUT_MS = 60000`) enters `POWER_SLEEP` (`B2`/`B3`).
- **`POWER_SLEEP`**: Enters `RP2040` `ROSC` dormant mode (`low_power_dormant_until_gpio_pin_state`) with OLED off (`B3`), ADC/I²C/timers stopped, and RAM preserved. Active-low `GP15` press wakes the MCU, debounces `20 ms`, restores clocks/peripherals via `wake_restore_peripherals()`, consumes the wake press, and redraws the paused screen once.
- **`Mechanical OFF`**: `SPST` switch disconnects `3×AA` upstream of `VSYS` (`< 1.00 mA`). Switching `ON` performs a clean cold boot.

![Pixel Eater Hierarchical State Machine](figures/pixel_eater_state_machine_diagram.png)
*(Vector source: [`figures/pixel_eater_state_machine_diagram.svg`](figures/pixel_eater_state_machine_diagram.svg))*

### Build Variants (`B0`–`B3`) & CMake Flags

| Build Flag | Variant | Behavior & Role |
|---|---|---|
| `-DPOWER_BUILD=0` | **`B0` (Reference)** | Same `10 s` pause logic & `30 Hz` game logic; CPU stays awake (`tight_loop_contents`), OLED stays ON |
| `-DPOWER_BUILD=1` | **`B1` (Display)** | `B0` + OLED off (`0xAE`) at `10 s` inactivity; CPU stays awake |
| `-DPOWER_BUILD=2` | **`B2` (CPU)** | `WFE` in Active + `40 ms` light sleep at `10 s` + `ROSC` dormant at `60 s`; OLED stays ON |
| `-DPOWER_BUILD=3` | **`B3` (Combined, default)** | Full low-power policy: OLED `0xAE` gating + `WFE` + `40 ms` light sleep + `ROSC` dormant |

| Optional CMake Flag | Default | Purpose |
|---|---|---|
| `-DPOWER_DIAG_LOG=<0\|1>` | `0` | Enables USB CDC stdio and prints RAM `power_mgr_dump_log()` on state transitions/wake (**keep `0` during all power/latency measurements**; RAM telemetry remains inspectable via SWD). |
| `-DPOWER_REPLAY_MODE=<0\|1>` | `0` | Enables the deterministic Experiment B 10-minute input replay (`0–120 s` active, `120–480 s` silent, external `GP15` wake → `120 s` active). Keep `0` for normal play, Steady-State, Exp A, Exp C, and demos. |
| `-DREPLAY_ACTIVE_DURATION_MS=<ms>` | `120000` | Overrides active replay window length when `POWER_REPLAY_MODE=1`. |
| `-DPOWER_LATENCY_PROBE=<0\|1>` | `0` | Enables `GP14` (`Pin 19`) timing marker HIGH on input/wake through completion of `ssd1306_show()` for Experiment C (`4 us` probe). Keep `0` for all power runs. |

---

## Building and Flashing

### 1. Build Any Single Variant (`low-power/`)

From the repository root using the VS Code Pico SDK tools under `~/.pico-sdk/`:

```zsh
~/.pico-sdk/cmake/v4.3.4/bin/cmake -S low-power -B low-power/build -G Ninja \
  -DPOWER_BUILD=3 -DPOWER_DIAG_LOG=0 -DPOWER_REPLAY_MODE=0 -DPOWER_LATENCY_PROBE=0
~/.pico-sdk/ninja/v1.13.2/ninja -C low-power/build
```

*(If `cmake` and `ninja` are already on `PATH`, substitute `cmake` and `cmake --build low-power/build`.)*

### 2. Build All Four Clearly Named Variants (`build-b0`–`build-b3`)

To generate separate build directories for `B0`–`B3` side by side (`pixel_eater.elf` and `pixel_eater.uf2` in each):

```zsh
for b in 0 1 2 3; do
  ~/.pico-sdk/cmake/v4.3.4/bin/cmake -S low-power -B "low-power/build-b${b}" -G Ninja \
    -DPOWER_BUILD=${b} -DPOWER_DIAG_LOG=0 -DPOWER_REPLAY_MODE=0 -DPOWER_LATENCY_PROBE=0
  ~/.pico-sdk/ninja/v1.13.2/ninja -C "low-power/build-b${b}"
done
```

### 3. Build the Untouched Original Archive (`original/code/`)

```zsh
~/.pico-sdk/cmake/v4.3.4/bin/cmake -S original/code -B original/code/build -G Ninja
~/.pico-sdk/ninja/v1.13.2/ninja -C original/code/build
```

### 4. Flash Firmware to the Raspberry Pi Pico

1. **Flip the battery `SPST` switch `OFF`** before connecting Pico USB.
2. Flash either via **`picotool`**:
   ```zsh
   ~/.pico-sdk/picotool/2.3.1/picotool/picotool load low-power/build/pixel_eater.elf -fx
   ```
   Or hold **`BOOTSEL`** while plugging in USB and copy `low-power/build/pixel_eater.uf2` to the mounted `RPI-RP2` drive.
3. Unplug Pico USB before turning the `SPST` battery switch `ON` for standalone or wattmeter tests.

### 5. Compile & Upload Arduino Measurement Rig Sketches (`arduino/`)

```zsh
CLI="/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli"

"$CLI" compile --fqbn arduino:avr:uno --warnings all arduino/ina219_diag
"$CLI" compile --fqbn arduino:avr:uno --warnings all arduino/wattmeter_logger
"$CLI" compile --fqbn arduino:avr:uno --warnings all arduino/latency_probe

PORT=(/dev/cu.usbserial-*(N) /dev/cu.usbmodem*(N))
PORT="${PORT[1]:?No /dev/cu.usbserial-* or /dev/cu.usbmodem* device found}"
"$CLI" upload -p "$PORT" --fqbn arduino:avr:uno arduino/wattmeter_logger
```

> [!NOTE]
> [`arduino/wattmeter_logger/wattmeter_logger.ino`](arduino/wattmeter_logger/wattmeter_logger.ino#L53-L61) enables `ENABLE_WAKE_TRIGGER 1` (`WAKE_TRIGGER_ACTIVE_HIGH 0`, open-drain `D4` LOW pulse at `t0 + 480 s`) with `SHUNT_OHMS = 0.010f`. Leave `D4` disconnected for manual `GP15` presses (or set `-DENABLE_WAKE_TRIGGER=0`), and if connecting `D4` directly to `GP15`, set the Seeeduino `5V/3V3` switch to **`3V3`** (or use an NPN pull-down with `WAKE_TRIGGER_ACTIVE_HIGH 1`). See [`arduino/README.md`](arduino/README.md) for full details.

---

## Reproduction Steps

Full workbench checklists are also documented in [`testing_guide.md`](testing_guide.md). Ensure any Arduino Serial Monitor window is **closed** before running `scripts/capture_csv.py`.

### Step 1: Rig Calibration Check (`ina219_diag`)
1. Flash `B3` (`-DPOWER_BUILD=3 -DPOWER_DIAG_LOG=0`) to the Pico and upload `arduino/ina219_diag` to the Seeeduino V4.3.
2. Open Serial Monitor at `115200` baud: confirm `SEN0291` detects at `0x45`, `R_shunt = 0.010 ohm`, `~0 mA` (`-1.00 mA` raw `1-LSB` offset) with `SPST OFF`, and `~1.00 mA` steady floor in `B3 Sleep`.

### Step 2: Steady-State Characterization (`B0`–`B3` + `Off`)
1. Upload `arduino/wattmeter_logger` to the Seeeduino V4.3.
2. Flash each Pico variant (`-DPOWER_BUILD=0..3 -DPOWER_DIAG_LOG=0 -DPOWER_REPLAY_MODE=0`) and run `scripts/capture_csv.py steady` (captures `3 × 30 s` runs at `20 Hz` per available state with Pico USB unplugged and identical static `PLAY` scene `score=0` when display is ON):
   ```zsh
   python3 scripts/capture_csv.py steady --build off
   python3 scripts/capture_csv.py steady --build b0
   python3 scripts/capture_csv.py steady --build b1
   python3 scripts/capture_csv.py steady --build b2
   python3 scripts/capture_csv.py steady --build b3
   ```

### Step 3: Experiment A (Timing, Edge Cases & Recovery Endurance)
1. **Part A1 (RAM Transition Log):** Flash `B3` with `-DPOWER_BUILD=3 -DPOWER_DIAG_LOG=1`, connect Pico USB (`SPST OFF`), open a `115200` baud serial terminal, and confirm `ACTIVE -> IDLE` (`~10 s`) and `IDLE -> SLEEP` (`~60 s` total) timestamps in `power_mgr_dump_log()` (reference log: [`data/exp_a/part_a1_diag_log.txt`](data/exp_a/part_a1_diag_log.txt)).
2. **Part A2 (Battery-Only Acceptance):** Re-flash `B3` with `-DPOWER_DIAG_LOG=0`, unplug Pico USB, power via `3×AA` + `SPST` switch, and verify the 5 edge cases, `30` consecutive Sleep/Wake cycles preserving score/positions, and `10` physical `Off`/`On` cold boots ([`data/exp_a/recovery_and_edge_case_log.csv`](data/exp_a/recovery_and_edge_case_log.csv)).

### Step 4: Experiment B (10-Minute Repeatable Usage Cycle, `B0`–`B3` × 3)
1. For each `POWER_BUILD` (`0`, `1`, `2`, `3`), build and flash the Pico with replay enabled:
   ```zsh
   ~/.pico-sdk/cmake/v4.3.4/bin/cmake -S low-power -B low-power/build -G Ninja \
     -DPOWER_BUILD=3 -DPOWER_DIAG_LOG=0 -DPOWER_REPLAY_MODE=1 -DPOWER_LATENCY_PROBE=0
   ~/.pico-sdk/ninja/v1.13.2/ninja -C low-power/build
   ~/.pico-sdk/picotool/2.3.1/picotool/picotool load low-power/build/pixel_eater.elf -fx
   ```
2. Unplug Pico USB, leave the joystick centered (`1500..2500`), start capture with `SPST OFF`, then flip `SPST ON` (`t0` auto-detected at `V_bus >= 1500 mV`) and wake via `GP15` at `t0 + 480 s`:
   ```zsh
   python3 scripts/capture_csv.py exp-b --build b0
   python3 scripts/capture_csv.py exp-b --build b1
   python3 scripts/capture_csv.py exp-b --build b2
   python3 scripts/capture_csv.py exp-b --build b3
   ```

### Step 5: Experiment C (Wake/Input Latency & Voltage Droop)
1. **Wake & Input Latency (`4 us` probe):** Set Seeeduino slide switch to **`3V3`**, connect `GP14 → D2`, `GP15 → D3`, `GND → GND`, upload `arduino/latency_probe` to Seeeduino, and flash `B3` with `-DPOWER_LATENCY_PROBE=1`:
   ```zsh
   ~/.pico-sdk/cmake/v4.3.4/bin/cmake -S low-power -B low-power/build -G Ninja \
     -DPOWER_BUILD=3 -DPOWER_DIAG_LOG=0 -DPOWER_REPLAY_MODE=0 -DPOWER_LATENCY_PROBE=1
   ~/.pico-sdk/ninja/v1.13.2/ninja -C low-power/build
   ~/.pico-sdk/picotool/2.3.1/picotool/picotool load low-power/build/pixel_eater.elf -fx
   ```
   Capture `>= 10` samples each (`Ctrl+C` when done):
   ```zsh
   python3 scripts/capture_csv.py single --out data/exp_c/wake_latency_b3.csv --duration 0 --raw
   python3 scripts/capture_csv.py single --out data/exp_c/input_latency_b3.csv --duration 0 --raw
   ```
2. **Supply Voltage Droop Trace:** Flash `B3` with `-DPOWER_LATENCY_PROBE=0`, upload `arduino/wattmeter_logger` to Seeeduino, and capture cold boot → Active → Sleep → multiple `GP15` wakes:
   ```zsh
   python3 scripts/capture_csv.py single --out data/exp_c/droop_trace.csv --duration 0 --wait-power-on --keep-comments
   ```

### Step 6: Regenerate Analysis Summary & Figures
```zsh
# Quantitative analysis + 4 results figures -> analysis_report.md & figures/
python3 scripts/analyze_data.py

# Hardware pinout & state-machine diagrams -> figures/
python3 scripts/generate_pinout_diagram.py
python3 scripts/generate_state_machine_diagram.py
```

---

## Verified Results and Demonstration Checklist

### Summary of Quantitative Results (`analysis_report.md`)

| Metric | `B0` (Ref) | `B1` (Display) | `B2` (CPU Sleep) | `B3` (Combined) | Target / Acceptance |
|---|---:|---:|---:|---:|---|
| **Steady `Active` Power** | `114.29 mW` (`25.10 mA`) | `113.57 mW` (`24.90 mA`) | `102.56 mW` (`22.55 mA`) | `102.51 mW` (`22.48 mA`) | `WFE` saves `10.3%` in Active |
| **Steady `Idle` Power** | `114.49 mW` (`25.30 mA`) | `104.60 mW` (`22.96 mA`) | `42.59 mW` (`9.26 mA`) | `32.25 mW` (`7.00 mA`) | `0xAE` + `40 ms` light sleep |
| **Steady `Sleep` Power** | N/A | N/A | `16.25 mW` (`3.50 mA`) | **`4.66 mW` (`1.00 mA`)** | **`>= 50%` drop vs. `B0` Idle → PASS (`-95.9%`)** |
| **Physical `Off` (`SPST`)** | — | — | — | `< 1.00 mA` (raw `-1.00 mA`) | Below `INA219` `0.010 Ω` resolution |
| **10-Min Cycle Energy (`E_600s`)** | `68.99 J` | `64.56 J` (`6.4%` saved) | `35.90 J` (`48.0%` saved) | **`31.80 J` (`53.9%` saved)** | **`>= 30%` savings vs. `B0` → PASS** |
| **Est. `3×AA` Cycle Life** *(estimate)* | `83.2 h` | `88.9 h` | `159.8 h` | **`180.4 h` (`2.17×`)** | `2500 mAh @ 4.5 V`, `0.85` derate (`9.562 Wh`) |
| **Exp A Endurance & Timing** | — | — | — | `10.03 s` / `60.01 s`; `5/5` edge; **`30/30`** wake; **`10/10`** off/on | **PASS** (zero RAM corruption) |
| **Exp C Max Latency (`B3`)** | — | — | — | Wake: **`57.71 ms`** (`57.33 ms` mean)<br>Input: **`52.35 ms`** (`33.31 ms` mean) | Wake `<= 500 ms` & Input `<= 100 ms` → **PASS** |
| **Min Observed `V_bus`** | — | — | — | `4.217 V` (Exp B min); `4.557–4.693 V` (droop trace) | `> 2.4 V` above `1.80 V` `RP2040` min |

Full per-run tables, steady-state trimming audits, break-even sleep analysis (`T_BE <= 218 ms`), and all four plots are in [`analysis_report.md`](analysis_report.md).

### Demonstration Build & Verification Checklist

- **Demo Firmware Build:** `-DPOWER_BUILD=3 -DPOWER_DIAG_LOG=0 -DPOWER_REPLAY_MODE=0 -DPOWER_LATENCY_PROBE=0`
- **Power Setup:** Standalone `3×AA` battery pack + `SPST` switch (**Pico USB completely disconnected**)
- **Demonstrated Behaviors:**
  1. Active gameplay (`>= 20 Hz` responsive avatar movement & dot collection)
  2. Automatic `10 s` `Idle` transition (`PAUSE` preserved in RAM, OLED `0xAE` off) & joystick/button wake
  3. Automatic `60 s` `Sleep` transition (`ROSC` dormant mode) & `GP15` button wake without USB/reset/reprogramming
  4. Preserved `score`, avatar position, dots, and `PAUSE` menu state across `Sleep` (wake press consumed cleanly)
  5. Physical `Off` via `SPST` switch and clean cold boot on switch `ON`
  6. Results summary slide citing `B0`–`B3` steady-state power, `53.9%` 10-minute energy reduction, `180.4 h` estimated cycle life, and `57.71 ms` max wake latency

# Pixel Eater — Hardware Testing & Measurement Guide

> **Does a testing guide already exist?**  
> Scattered checklists and protocol notes already exist in [`project_plan.md`](project_plan.md) (Section 3), [`next_steps.md`](next_steps.md) (Sections 2–3), [`behavior_tasks.md`](behavior_tasks.md) (Task 7.2), [`README.md`](README.md), and [`arduino/README.md`](arduino/README.md), **but no single workbench guide previously consolidated exact firmware builds, pin-level wiring diagrams, and per-run data-collection requirements for every experiment.** This file brings all of them together.

---

## 0. Shared Baseline: Pixel Eater Hardware & Firmware Build Matrix

### 0.1 Core Handheld Wiring (Common to All Experiments)

All GPIO/pin assignments below reflect [`low-power/src/main.c`](low-power/src/main.c), [`low-power/src/game-lib/game.h`](low-power/src/game-lib/game.h), and [`original/ENPM615 Final Project Report.pdf`](original/ENPM615%20Final%20Project%20Report.pdf):

```text
                       ┌─────────────────────────────┐
  [3xAA Pack (~4.5V)]  │    Raspberry Pi Pico        │
   + ──► [SPST Switch]─┼──► Pin 39 (VSYS)  (via INA219 IN+/IN- when logging)
   - ──► [Common GND] ─┼──► Pin 38 / 23 / 18 (GND)   │
                       │                             │
  [SSD1306 128x64 OLED]│                             │
   VCC ◄───────────────┼─── Pin 36 (3V3 OUT)         │
   GND ◄───────────────┼─── Pin 38 (GND)             │
   SDA ◄──────────────►├─── Pin 6  (GP4 / I2C0 SDA)  │
   SCL ◄──────────────►├─── Pin 7  (GP5 / I2C0 SCL)  │
                       │                             │
  [HiLetGo Joystick]   │                             │
   VCC ◄───────────────┼─── Pin 36 (3V3 OUT)         │
   GND ◄───────────────┼─── Pin 23 (GND)             │
   VRx / VRy ──────────┼──► Pin 31 (GP26 / ADC0)  *  │
   VRy / VRx ──────────┼──► Pin 32 (GP27 / ADC1)  *  │
   SW  (unused)        │    Pin 21 (GP16)            │
                       │                             │
  [Push Button]        │                             │
   Pin A ──────────────┼──► Pin 20 (GP15, active-low)│
   Pin B ──────────────┼──► Pin 18 (GND)             │
                       └─────────────────────────────┘
```

*\*Note on Joystick Axes ([`next_steps.md`](next_steps.md#L31)):* [`readJoyStick()`](low-power/src/main.c#L45-L69) reads `ADC0` (`GP26`, Pin 31) for `move.x` and `ADC1` (`GP27`, Pin 32) for `move.y`, while [`game.h`](low-power/src/game-lib/game.h#L15-L16) defines `JOYSTICK_X_PIN 27` and `JOYSTICK_Y_PIN 26`. Confirm physical direction polarity during Pre-Test Bring-Up below.

### 0.2 Firmware Build & Flash Reference (`low-power/`)

Run from [`low-power/`](low-power/CMakeLists.txt):

```zsh
cd low-power
CMAKE="$HOME/.pico-sdk/cmake/v4.3.4/bin/cmake"
NINJA="$HOME/.pico-sdk/ninja/v1.13.2/ninja"
PICOTOOL="$HOME/.pico-sdk/picotool/2.3.1/picotool/picotool"

# Configure and build any variant:
"$CMAKE" -B build -G Ninja -DPOWER_BUILD=<0|1|2|3> -DPOWER_DIAG_LOG=<0|1> -DPOWER_REPLAY_MODE=<0|1>
"$NINJA" -C build

# Flash via picotool (or hold BOOTSEL and copy build/pixel_eater.uf2 to RPI-RP2):
"$PICOTOOL" load build/pixel_eater.elf -fx
```

| Variant | `-DPOWER_BUILD` | Behavior Summary |
|---|---|---|
| **`B0` (Reference)** | `0` | Pause logic at `10 s`; CPU stays awake (`tight_loop_contents`), OLED stays ON |
| **`B1` (Display)** | `1` | `B0` + OLED power-off (`0xAE`) at `10 s` inactivity; CPU stays awake |
| **`B2` (CPU Sleep)** | `2` | `40 ms` light sleep at `10 s`, RP2040 dormant sleep at `60 s`; OLED stays ON |
| **`B3` (Combined)** | `3` | OLED power-off (`0xAE`) + `40 ms` light sleep at `10 s`, dormant sleep at `60 s` |

> [!CAUTION]
> **Battery & USB Safety:** Keep the Pico's USB cable **unplugged** (and `-DPOWER_DIAG_LOG=0`) during every power and battery-wake run. If you must plug USB into the Pico to flash new firmware, turn the mechanical battery `SPST` switch **OFF** first.

---

## 1. Pre-Test Rig Calibration & Hardware Audit

Complete this once before collecting formal experimental data.

### What to Flash
- **Pico:** Build **`B3`** with normal mode (`-DPOWER_BUILD=3 -DPOWER_DIAG_LOG=0 -DPOWER_REPLAY_MODE=0`).
- **Seeeduino V4.3:** Flash [`arduino/ina219_diag/ina219_diag.ino`](arduino/ina219_diag/ina219_diag.ino) via Arduino IDE or `arduino-cli` (`115200` baud).

### Hardware & Wiring Diagram

```text
  [3xAA Pack +] ──► [SPST Off Switch] ──► [SEN0291 IN+]
                                           [SEN0291 IN-] ──► Pico Pin 39 (VSYS)
  [3xAA Pack -] ─────────────────────────► [Shared GND]  ◄── Pico Pin 38/23 + SEN0291 GND + Seeeduino GND

  [Seeeduino V4.3] ──(Grove I2C: A4=SDA, A5=SCL, VCC, GND)──► [SEN0291 I2C Port]
        ▲
        └── Mac USB (Serial 115200 baud; Pico USB UNPLUGGED)
```

### What to Run & Collect
1. **Joystick Axis & Deadband Check (on Pico):**
   - Boot `B3` and test left/right/up/down movement in `PLAY` and `Continue`/`Quit` selection in `PAUSE`.
   - Record which physical pin (`GP26` Pin 31 vs. `GP27` Pin 32) corresponds to `VRx` and `VRy` on your module, and verify `game.h` vs. `readJoyStick()` alignment ([`next_steps.md`](next_steps.md#L31)).
   - Leave joystick centered for `15 s` and confirm `PAUSE` triggers at `10 s` (resting ADC stays inside `1500..2500`).
2. **SEN0291 Diagnostic Output (from `ina219_diag.ino` Serial Monitor):**
   - **Detected INA219 I²C address** (`0x40`, `0x41`, `0x44`, or `0x45`) and physical `A0`/`A1` DIP switch setting.
   - **Shunt resistor marking** between `IN+`/`IN-` (`R010` = `0.010 Ω`).
   - **Zero-current baseline (`SPST Switch OFF`):** Confirm `bus_mV ≈ 0` and `I_shunt ≈ 0.0 mA`.
   - **Active shunt drop (`SPST Switch ON`, Active gameplay):** Record `bus_mV` and `shunt_drop_mV` (measurement-induced voltage drop).
   - **Sleep noise floor (`B3` after `60 s`):** Check whether `I_shunt` stays steady or jitters around `1.0 mA` steps.
   - **Optional DMM cross-check:** Measure steady `B0` Active current in series with a handheld multimeter to check if `SHUNT_SCALE` in `wattmeter_logger.ino` needs calibration.
3. **Hardware Inventory Notes (for Report):**
   - Confirm OLED PCB marking/controller (`SSD1306` vs. `SH1106`), OLED address (`0x3C`/`0x3D`), onboard I²C pull-ups, `3V3` supply pin (Pin 36), `GP16` (`SW` unused/wired), and `3×AA` open-circuit battery voltage.

---

## 2. Steady-State Power Characterization (`B0`–`B3` + Physical `Off`)

Measure stable per-state current, bus voltage, and power across every valid state.

### What to Flash
- **Pico (4 builds, flashed sequentially):**
  - `-DPOWER_BUILD=0 -DPOWER_DIAG_LOG=0 -DPOWER_REPLAY_MODE=0` (`B0`)
  - `-DPOWER_BUILD=1 -DPOWER_DIAG_LOG=0 -DPOWER_REPLAY_MODE=0` (`B1`)
  - `-DPOWER_BUILD=2 -DPOWER_DIAG_LOG=0 -DPOWER_REPLAY_MODE=0` (`B2`)
  - `-DPOWER_BUILD=3 -DPOWER_DIAG_LOG=0 -DPOWER_REPLAY_MODE=0` (`B3`)
- **Seeeduino V4.3:** Close any open Serial Monitor, then flash [`arduino/wattmeter_logger/wattmeter_logger.ino`](arduino/wattmeter_logger/wattmeter_logger.ino) (`20 Hz`, `ENABLE_WAKE_TRIGGER 0`):
  ```zsh
  CLI="/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli"
  PORT=(/dev/cu.usbserial-*(N) /dev/cu.usbmodem*(N))
  PORT="${PORT[1]:?No /dev/cu.usbserial-* or /dev/cu.usbmodem* device found}"
  "$CLI" upload -p "$PORT" --fqbn arduino:avr:uno arduino/wattmeter_logger
  ```
  *(Leave the Serial Monitor closed afterward so `capture_csv.py` can open the port.)*

### Connected Hardware & Wiring
- Identical to **Section 1** (`3×AA -> SPST Switch -> SEN0291 IN+/IN- -> Pico VSYS`, Seeeduino Grove I²C to `SEN0291`, Pico USB **unplugged**, joystick centered).

### Runs & What to Collect
Collect **3 independent `>= 30 s` CSV logs** (`>= 600` rows each at `20 Hz`) for every available state (`10` combinations × `3` runs = `30` files + `3` `Off` files):

| Build | States to Log (`3 × >= 30 s` each) | How to Enter & Hold State | Suggested CSV Filename (`data/steady_state/`) |
|---|---|---|---|
| **`Off`** | Physical `Off` | Flip `SPST` switch `OFF`, remove Pico USB | `off_run{1..3}.csv` |
| **`B0`** | `Active`, `Idle` | **Active:** Press `GP15` once to enter `PLAY` (`score = 0`, 10 static dots, identical scene across builds); lightly tap/nudge stick every `~5 s` to keep `Active` (or capture steady `PLAY` segments before `10 s` / use `PAUSE` with identical static image if preferred — keep OLED image identical!).<br>**Idle:** Stop input for `10 s` (`PAUSE` screen ON, CPU awake). | `b0_active_run{1..3}.csv`, `b0_idle_run{1..3}.csv` |
| **`B1`** | `Active`, `Idle` | **Active:** Same static `PLAY` scene.<br>**Idle:** Wait `10 s` (`OLED OFF`, CPU awake). | `b1_active_run{1..3}.csv`, `b1_idle_run{1..3}.csv` |
| **`B2`** | `Active`, `Idle`, `Sleep` | **Active:** Same static `PLAY` scene.<br>**Idle:** `10–60 s` window (`OLED ON`, `40 ms` light sleep — record `>= 30 s` inside this `50 s` window).<br>**Sleep:** Wait `>= 60 s` (`OLED ON`, RP2040 dormant). | `b2_active_run{1..3}.csv`, `b2_idle_run{1..3}.csv`, `b2_sleep_run{1..3}.csv` |
| **`B3`** | `Active`, `Idle`, `Sleep` | **Active:** Same static `PLAY` scene.<br>**Idle:** `10–60 s` window (`OLED OFF`, `40 ms` light sleep).<br>**Sleep:** Wait `>= 60 s` (`OLED OFF`, RP2040 dormant). | `b3_active_run{1..3}.csv`, `b3_idle_run{1..3}.csv`, `b3_sleep_run{1..3}.csv` |

**Automated Capture (Recommended — writes all `30 s` CSVs with exact filenames):**
Run [`scripts/capture_csv.py`](scripts/capture_csv.py) from the repo root for whichever build is currently flashed on the Pico (keeps the Seeeduino serial port open between runs and prints mean/range summaries immediately; zero external Python dependencies):

```zsh
# Capture Off and B3 first if B3 is already flashed on the Pico:
python3 scripts/capture_csv.py steady --build off
python3 scripts/capture_csv.py steady --build b3

# Then flash B0, B1, and B2 onto the Pico sequentially (switch OFF before USB):
python3 scripts/capture_csv.py steady --build b0
python3 scripts/capture_csv.py steady --build b1
python3 scripts/capture_csv.py steady --build b2
```
*(Pass `--state sleep --run 2` to redo a single run, `--duration 31` for a 1-second margin above `>= 600` rows, or `--port /dev/cu.usbserial-...` if multiple serial devices are connected. On `B2`/`B3` `Idle`, press Enter right after `10 s` so the `30 s` capture finishes inside the `10–60 s` window.)*

**Important Fairness Rules:**
- Keep the OLED image identical (e.g., `START` screen or static `PLAY` screen at `score = 0` with `GAME_RNG_DEFAULT_SEED`) across all display-on comparisons (`B0`–`B3` Active, `B0`/`B2` Idle, `B2` Sleep).
- For each run, record: CSV file (`timestamp_ms, bus_voltage_mV, current_mA, power_mW`), mean & min–max range, and battery `V_bus`.

---

## 3. Experiment A — State Transitions, Edge Cases & Recovery Endurance

Verify state transition timing (`10 s ± 1 s`, `60 s ± 1 s`), input edge cases, RAM state preservation, and `30` Sleep/Wake + `10` Off/On endurance cycles.

### What to Flash
- **Part A1 (Timing & RAM Log Audit — USB Diagnostic Run):**
  - Flash **`B3`** (`-DPOWER_BUILD=3 -DPOWER_DIAG_LOG=1 -DPOWER_REPLAY_MODE=0`), and spot-check `B0`–`B2` if desired.
- **Part A2 (Battery-Only Recovery, Edge Cases & Endurance):**
  - Flash **`B3`** (`-DPOWER_BUILD=3 -DPOWER_DIAG_LOG=0 -DPOWER_REPLAY_MODE=0`) for all battery-only Sleep/Wake and Off/On tests (plus spot-check `Idle` wake on `B0`–`B2` with `-DPOWER_DIAG_LOG=0`).

### Connected Hardware & Wiring
- **Part A1:** Standard Pico handheld (`OLED` + `Joystick` + `GP15 Button`) connected to Mac USB Serial (`115200` baud) with `SPST` battery switch **OFF** (running off USB to read `power_mgr_dump_log()` output).
- **Part A2:** **Pico USB UNPLUGGED.** Handheld powered purely by `3×AA` pack + `SPST` switch (optionally routed through `SEN0291` + `wattmeter_logger` so you can watch current drop into Sleep and jump on Wake without touching USB).

### What to Test & Collect

1. **Transition Thresholds (Part A1 + Stopwatch on Part A2):**
   - `Active -> Idle`: Confirm `10 s ± 1 s` from last valid input (`POWER_CAUSE_INACTIVITY_10S` in diagnostic log; screen changes `PLAY -> PAUSE` / OLED turns off).
   - `Idle -> Sleep`: Confirm `60 s ± 1 s` **from last valid input** (`50 s` after `Idle` entry; `POWER_CAUSE_INACTIVITY_60S`).
2. **Edge-Case Checklist (Record Pass/Fail + Observations):**
   - **Joystick wake from `Idle` (`B0`–`B3`):** Move stick during `Idle` → returns to `Active` on `PAUSE` screen.
   - **Centered joystick noise immunity in `Idle`:** Leave stick centered (and lightly vibrate/tap breadboard without pushing outside deadband) during `10–60 s` → must still reach `Sleep` at `60 s`.
   - **Held `GP15` button past `60 s`:** Hold `GP15` down across the `60 s` mark → must not rapidly loop wake/sleep ([`power_mgr.c`](low-power/src/power_mgr/power_mgr.c#L92-L94) waits for release before arming dormant wake).
   - **Input right at `60 s` transition boundary:** Press `GP15` right as `60 s` expires → verify `SLEEP_RACE_ABORT` or clean wake with zero lockup.
   - **Wake press consumption:** Wake from `Sleep` with a single `GP15` press → verify OLED restores **`PAUSE` screen with `Continue` still highlighted** (must NOT accidentally enter `PLAY` or `Quit`).
3. **30 Consecutive Sleep/Wake Cycles (Battery Only, `B3`, USB Unplugged):**
   - Enter `PLAY`, eat a few dots so `score > 0` (note exact `score` and avatar position).
   - Repeat **30 times**: wait `60 s` for `Sleep` → press `GP15` once → verify OLED restores within `< 0.5 s` with identical `score`, avatar position, and dot pattern, then press `GP15` to enter `PLAY` and let it idle/sleep again (or stay on `PAUSE` and let it re-sleep after `60 s`).
   - Log a 30-row table: `cycle_1..30 | wake_ok (Y/N) | state_preserved (Y/N) | notes`.
4. **10 Physical Off/On Cycles (`B3`):**
   - During `PLAY`, flip `SPST` switch `OFF`, wait `3 s`, flip `ON`.
   - Repeat **10 times** and log: `cycle_1..10 | clean_boot (Y/N) | oled_i2c_ok (Y/N) | notes`.

---

## 4. Experiment B — Repeatable 10-Minute Usage Cycle (`B0`–`B3` × 3 = 12 Runs)

Measure whole-device energy ($E_{\text{cycle}}$), average power, and relative savings over the standardized `600 s` usage profile across all four builds.

### What to Flash
- **Pico (4 builds, flashed sequentially from the repo root; turn battery switch `OFF` before plugging Pico USB):**
  ```zsh
  # Replace POWER_BUILD=3 with 0, 1, or 2 for B0, B1, or B2:
  cmake -S low-power -B low-power/build -G Ninja -DPOWER_BUILD=3 -DPOWER_DIAG_LOG=0 -DPOWER_REPLAY_MODE=1
  cmake --build low-power/build
  ```
  *(Flash `low-power/build/pixel_eater.uf2` to the Pico, then unplug Pico USB before switching battery `ON`. Optional pre-check: flash `B3` with `-DPOWER_DIAG_LOG=1 -DPOWER_REPLAY_MODE=1 -DREPLAY_ACTIVE_DURATION_MS=15000` over USB once beforehand to preview replay phase transitions, then switch back to `-DPOWER_DIAG_LOG=0` and default `120000 ms` for real runs.)*
- **Seeeduino V4.3:** Ensure [`arduino/wattmeter_logger/wattmeter_logger.ino`](arduino/wattmeter_logger/wattmeter_logger.ino) (`115200` baud) is flashed and any Serial Monitor is closed:
  ```zsh
  CLI="/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli"
  PORT=(/dev/cu.usbserial-*(N) /dev/cu.usbmodem*(N))
  PORT="${PORT[1]:?No /dev/cu.usbserial-* or /dev/cu.usbmodem* device found}"
  "$CLI" upload -p "$PORT" --fqbn arduino:avr:uno arduino/wattmeter_logger
  ```

### Connected Hardware & Wiring Diagram

**Standard Configuration (Manual `GP15` Press at `t = 480 s`):**  
Use the exact **Section 1** inline wiring (`ENABLE_WAKE_TRIGGER 0` in `wattmeter_logger.ino`). Watch `wattmeter_logger`'s `LED_BUILTIN` flash (and `# EVENT exp_b_wake_480s`) at `t_0 + 480 s`, then press `GP15` once manually.

**Optional Automated Configuration (`ENABLE_WAKE_TRIGGER 1` via NPN Open-Drain):**  
*(Keeps Pico `GP15` completely safe even if Seeeduino slide switch is `5 V`.)*

```text
  [Same Section 1 Inline Power + Grove I2C Wiring]

  Seeeduino D4 ──[1 kOhm]──► Base (B) [2N2222 / 2N3904 NPN]
                                        ├── Collector (C) ──► Pico Pin 20 (GP15)
                                        └── Emitter (E)   ──► Shared GND (Pico Pin 18)
```
*(Alternatively, if using `WAKE_TRIGGER_ACTIVE_HIGH 0` with no transistor, you MUST set the Seeeduino `5V`/`3V3` switch to **`3V3`** before connecting `D4` directly to `GP15`.)*

### Run Procedure & What to Collect (`12` Runs Total)
You can automate the `600 s` CSV captures (including automatic `t_0` detection when flipping the switch `ON`, `480 s` wake prompt, and `# EVENT` logging) with [`scripts/capture_csv.py`](scripts/capture_csv.py):

```zsh
python3 scripts/capture_csv.py exp-b --build b0   # writes b0_cycle_run1..3.csv
python3 scripts/capture_csv.py exp-b --build b1
python3 scripts/capture_csv.py exp-b --build b2
python3 scripts/capture_csv.py exp-b --build b3
```

For each build (`B0`, `B1`, `B2`, `B3`), perform **3 independent 600 s runs**:
1. Disconnect Pico USB, leave physical joystick untouched/centered, verify `SPST` battery switch is `OFF`.
2. Start CSV capture on Mac (`data/exp_b/b{0..3}_cycle_run{1..3}.csv`) confirming `~0 mA`.
3. Flip `SPST` switch **ON** (`t_0` automatically detected when `V_bus >= 1500 mV`):
   - `0–120 s`: `REPLAY_ACTIVE_1` automatically presses Start (`0.5 s`) and plays deterministic moves.
   - `120–480 s`: Injection stops; `Idle` triggers at `~130 s`, `Sleep` triggers at `~180 s` (`B2`/`B3`).
   - `480 s`: Press `GP15` once (or let `D4` trigger pulse) → `REPLAY_ACTIVE_2` wakes, clicks **Continue**, and replays `120 s` of gameplay.
   - `600 s`: `wattmeter_logger` blinks 3× (`# EVENT exp_b_end_600s`). Stop CSV capture and flip `SPST` switch `OFF`.
4. **Data to record per run:**
   - Full `600 s` CSV (`timestamp_ms, bus_voltage_mV, current_mA, power_mW`).
   - **Actual observed transition timestamps** from the CSV / stopwatch (`t_0`, `t_idle_enter`, `t_sleep_enter`, `t_wake`, `t_end`) to compute actual `Active`, `Idle`, and `Sleep` dwell durations (do not assume nominal `250 s / 50 s / 300 s`).

---

## 5. Experiment C — Transition Latency & Supply Voltage Droop

Measure `>= 10` button-wake latencies (`<= 500 ms` target), `>= 10` input-response latencies (`<= 100 ms` target), and check `VSYS` / `3V3` stability during startup, wake, and display refresh.

> [!IMPORTANT]
> **Method C1 (`GP14` Marker GPIO) vs. Method C2 (Video):** The opt-in `GP14` (Pin 19) timing marker is available behind `-DPOWER_LATENCY_PROBE=1` (defaults to `0` so `B0`–`B3` power builds are unaffected). Use either **Method C1** (`arduino/latency_probe` + `-DPOWER_LATENCY_PROBE=1` or logic analyzer) or **Method C2** (high-fps video, with `-DPOWER_LATENCY_PROBE=0`).

### What to Flash
- **Pico (from the repo root; turn battery switch `OFF` before plugging Pico USB):**
  ```zsh
  # Method C1 (GP14 latency marker enabled) for Wake Latency (B3/B2) and Input Latency (B0-B3):
  cmake -S low-power -B low-power/build -G Ninja -DPOWER_BUILD=3 -DPOWER_DIAG_LOG=0 -DPOWER_REPLAY_MODE=0 -DPOWER_LATENCY_PROBE=1
  cmake --build low-power/build
  ```
  *(Swap `POWER_BUILD=3` for `2` when checking `B2` wake/input latency, or `0`/`1` for `B0`/`B1` input latency. For **Voltage Droop** or **Method C2** without probe wiring, set `-DPOWER_LATENCY_PROBE=0`.)*
- **Seeeduino V4.3:**
  - **For Method C1 (`latency_probe.ino`)** *(set Seeeduino `5V`/`3V3` switch to **`3V3`** first if wiring `D2`/`D3` to Pico)*:
    ```zsh
    CLI="/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli"
    PORT=(/dev/cu.usbserial-*(N) /dev/cu.usbmodem*(N))
    PORT="${PORT[1]:?No /dev/cu.usbserial-* or /dev/cu.usbmodem* device found}"
    "$CLI" upload -p "$PORT" --fqbn arduino:avr:uno arduino/latency_probe
    ```
  - **For Voltage Droop Check (or Method C2 Video + Power Trace)** *(uses [`wattmeter_logger.ino`](arduino/wattmeter_logger/wattmeter_logger.ino))*:
    ```zsh
    CLI="/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli"
    PORT=(/dev/cu.usbserial-*(N) /dev/cu.usbmodem*(N))
    PORT="${PORT[1]:?No /dev/cu.usbserial-* or /dev/cu.usbmodem* device found}"
    "$CLI" upload -p "$PORT" --fqbn arduino:avr:uno arduino/wattmeter_logger
    ```

### Connected Hardware & Wiring Diagrams

#### Method C1 — Secondary MCU Counter (`arduino/latency_probe.ino`) or Logic Analyzer
> [!CAUTION]
> **Set the Seeeduino V4.3 `5V`/`3V3` slide switch to `3V3` BEFORE connecting `D2` or `D3` to Pico GPIOs!**

```text
  [Pico powered by 3xAA Battery via SPST Switch, Pico USB UNPLUGGED]

  Pico Marker GPIO (once added, e.g. GP14 / Pin 19) ──► Seeeduino D2 (INT0)  [or Logic Analyzer Ch2]
  Pico Pin 20 (GP15, active-low wake button)        ──► Seeeduino D3 (INT1)  [or Logic Analyzer Ch1]
  Pico Pin 18 / 23 / 38 (GND)                       ──► Seeeduino GND        [or Logic Analyzer GND]
```
*(Without a marker GPIO, a logic analyzer can probe `Ch1 = GP15 (Pin 20)` and `Ch2 = I2C SCL/SDA (Pin 7/6)` to measure `GP15` press to end of the SSD1306 I²C frame transfer!)*

#### Method C2 — High-FPS Video Method (No Extra Probe Wiring)
- Place phone/camera (`>= 120 fps` or `240 fps` slow-mo) framing both the physical `GP15` button / joystick and the OLED screen on `3×AA` battery power.
- Method resolution = `1000 / fps` ms (`4.17 ms` at `240 fps`, `8.33 ms` at `120 fps`).

#### Voltage Droop Setup
- Use **Section 1** inline `wattmeter_logger.ino` (`SEN0291` on `VSYS`) and/or an oscilloscope AC/DC probe across `Pico Pin 39 (VSYS)` and `Pin 36 (3V3 OUT)` to `Pin 38 (GND)` during cold boot, `GP15` dormant wake, and OLED `0xAF` + full-buffer refresh.

### What to Collect
1. **Wake Latency (`>= 10` samples for `B3`, plus `B2` comparison):**
   - Allow `60 s` inactivity to enter `SLEEP`, press `GP15`, record `button_to_done_ms` (`t_wake`).
   - Report **all 10+ values**, **mean**, **max observed latency** (target `<= 500 ms`), and **method resolution** (`4 µs` for `latency_probe.ino`, `1 / fps` for video).
2. **Input-Response Latency (`>= 10` samples across `Active` / `Idle`):**
   - Deflect joystick (or press `GP15` in `Active`/`Idle`), record trigger-to-`ssd1306_show()` completion (`t_input`).
   - Report **all 10+ values**, **mean**, **max observed latency** (target `<= 100 ms`), and **method resolution**.
3. **Supply Voltage Stability:**
   - Record minimum observed `V_bus` (`VSYS`) and `3V3(OUT)` during startup, wake, and display refresh; confirm `V_bus` stays comfortably above RP2040 minimum (`>= 1.8 V`) with zero brownout resets.

**Capture Commands (Serial Monitor closed):**
```zsh
# Voltage droop trace across cold boot -> Active -> Sleep (60 s) -> GP15 wake (ctrl+C to stop):
python3 scripts/capture_csv.py single --out data/exp_c/droop_trace.csv --duration 0 --wait-power-on --keep-comments

# Only if using Method C1 (latency_probe.ino flashed on Seeeduino; Ctrl+C after 10+ samples):
python3 scripts/capture_csv.py single --out data/exp_c/wake_latency_b3.csv --duration 0 --raw
python3 scripts/capture_csv.py single --out data/exp_c/input_latency_b3.csv --duration 0 --raw
```

---

## 6. Recommended `data/` Folder Organization

Organizing raw evidence consistently makes downstream Python analysis scripts straightforward:

```text
data/
├── rig_calibration/
│   └── ina219_diag_notes.txt
├── steady_state/
│   ├── off_run1.csv ... off_run3.csv
│   ├── b0_active_run1.csv ... b0_idle_run3.csv
│   ├── b1_active_run1.csv ... b1_idle_run3.csv
│   ├── b2_active_run1.csv ... b2_sleep_run3.csv
│   └── b3_active_run1.csv ... b3_sleep_run3.csv
├── exp_a/
│   └── recovery_and_edge_case_log.csv
├── exp_b/
│   ├── b0_cycle_run1.csv ... b0_cycle_run3.csv
│   ├── b1_cycle_run1.csv ... b1_cycle_run3.csv
│   ├── b2_cycle_run1.csv ... b2_cycle_run3.csv
│   └── b3_cycle_run1.csv ... b3_cycle_run3.csv
└── exp_c/
    ├── wake_latency_b3.csv
    ├── input_latency_b3.csv
    └── droop_trace.csv
```

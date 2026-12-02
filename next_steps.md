# Next Steps — Pixel Eater Low-Power Handheld Project

**Source Specification:** [Zachary_Steinberg_Final_Project_Assignment.docx](Zachary_Steinberg_Final_Project_Assignment.docx)  
**Detailed Task Checklist:** [behavior_tasks.md](behavior_tasks.md)  
**Project Roadmap:** [project_plan.md](project_plan.md)  
**Active Branch:** `low-power` (Pico SDK `2.3.1`, ARM GCC `15_2_Rel1`)

---

## Current Baseline (Already Implemented in `low-power/`)

- Centralized `power_mgr` FSM (`POWER_ACTIVE`, `POWER_IDLE`, `POWER_SLEEP`) with `10 s` Idle and `60 s` Sleep timeouts, RAM dwell accumulators (`dwell_us[]`), and 64-entry transition log (`log[]`) in [`low-power/src/power_mgr/`](low-power/src/power_mgr/power_mgr.h).
- Build-flag matrix (`-DPOWER_BUILD=0|1|2|3` for `B0`–`B3`) in [`low-power/CMakeLists.txt`](low-power/CMakeLists.txt) with USB and UART stdio disabled (`0`) and `GP25` onboard LED turned off after boot I²C scan.
- Encapsulated `game_state_t` with deterministic `xorshift32` PRNG (`GAME_RNG_DEFAULT_SEED`) and dirty-flag rendering (`display_dirty`) in [`low-power/src/game-lib/`](low-power/src/game-lib/game.h) and [`low-power/src/main.c`](low-power/src/main.c).
- `GP15` GPIO interrupt with ~20 ms debounce (`BUTTON_DEBOUNCE_US`) and ~30 Hz (`ACTIVE_FRAME_PERIOD_MS 33`) non-blocking superloop.
- SSD1306 display-off (`0xAE`) / display-on (`0xAF`) gating and `pico_low_power` light sleep (`low_power_sleep_for_ms`) + RP2040 ROSC dormant wake (`low_power_dormant_until_gpio_pin_state`).

*(Note: Startup joystick center calibration and noise-derived deadband are intentionally deferred/excluded from the firmware update plan per current project scope; the existing `1500..2500` deadband is retained.)*

---

## 1. Firmware Fixes & Test Instrumentation (`low-power/`)

- [x] **Fix `B0`/`B1` `IDLE` CPU wait fairness bug:** Replaced `sleep_ms(IDLE_POLL_PERIOD_MS)` with a `tight_loop_contents()` busy-wait loop in [`power_mgr.c`](low-power/src/power_mgr/power_mgr.c) so `B0` and `B1` keep the CPU awake in `IDLE`.
- [x] **Close sleep-entry button race window:** Removed the 1-tick gap by entering `power_mgr_enter_dormant()` directly on `POWER_IDLE -> POWER_SLEEP` and checking `has_input` in the `POWER_SLEEP` fallback path in [`power_mgr.c`](low-power/src/power_mgr/power_mgr.c).
- [x] **Eliminate redundant stale frame redraw on wake:** Extracted `render_screen_frame()` in [`main.c`](low-power/src/main.c), removed the stale `ssd1306_show()` call from `power_mgr_wake_to_active()`, rendered the restored screen once on wake with neutral inputs, and synced the `PAUSE` screen for `B0`/`B2` on `IDLE` entry.
- [x] **Add RAM log retrieval path:** Added `-DPOWER_DIAG_LOG=0|1` in [`CMakeLists.txt`](low-power/CMakeLists.txt) and `power_mgr_dump_log()` in [`power_mgr.c`](low-power/src/power_mgr/power_mgr.c) (kept `0` for power runs; RAM telemetry remains inspectable via SWD).
- [x] **Audit low-leakage GPIO state & minor guards:** Added `LOW_LEAKAGE_EXCLUDE_MASK` + `low_power_set_pins_low_leakage_exclude_mask()` before dormant sleep with full I²C/ADC/LED/IRQ restoration in `wake_restore_peripherals()`, added `g_button_debounce_armed` cold-boot guard, and gated `stdio_init_all()` on `POWER_DIAG_LOG`.
- [x] **Add Experiment B deterministic 10-minute input-replay mode:** Implemented opt-in `-DPOWER_REPLAY_MODE=1` (plus optional `-DREPLAY_ACTIVE_DURATION_MS=120000` override) in [`low-power/src/replay/`](low-power/src/replay/replay.h), [`CMakeLists.txt`](low-power/CMakeLists.txt), and [`main.c`](low-power/src/main.c) (`0–120 s` boot-anchored replay with `START -> PLAY` pulse, `120–480 s` injection off, `480 s` external `GP15` wake -> wake-anchored `PAUSE -> PLAY` pulse + `120 s` replay).
- [ ] **Add Experiment C GPIO timing-marker pin (Deferred for later):** Instrument a spare GPIO pin (opt-in via build flag) to pulse HIGH at input detection / wake resume and LOW immediately after `ssd1306_show()` completes I²C transmission.
- [x] **Verify physical joystick axis mapping:** Confirmed on hardware that gameplay, `GP15` button, `10 s` `Idle`, joystick wake, and `Sleep` wakeup all work properly with the existing [`readJoyStick()`](low-power/src/main.c) (`ADC0`→X, `ADC1`→Y) and [`game.h`](low-power/src/game-lib/game.h) configuration (left as-is).
- [x] **Verify `original/code/` integrity and compile all `B0`–`B3` builds:** Restored `original/` on `low-power` to match untouched `main` (`f06f3b9`) and verified clean compilation across `B0`–`B3` and `POWER_DIAG_LOG=1`.

---

## 2. Hardware Setup & Measurement Rig

- [ ] **Document exact hardware details:** Confirm board/MCU (`Raspberry Pi Pico`, `RP2040`), OLED module/controller (`SSD1306` vs. `SH1106`), OLED supply voltage, I²C pull-up resistors, onboard RT6150B regulator behavior, `GP25` LED, joystick circuit (and whether `GP16` SW pin is wired), and `GP15` active-low button.
- [ ] **Validate battery & mechanical `Off` switch wiring:** Confirm 3×AA (or selected portable pack) voltage range, polarity, SPST switch placement disconnecting **all** device loads upstream of `VSYS`, and zero USB/debugger connection during battery tests.
- [x] **Prove battery-only Dormant wake & peripheral recovery:** Verify `GP15` wakes the device from Dormant mode **on battery power without USB, reset, or reprogramming**, confirm battery pack does not auto-shutoff during Sleep, and confirm ADC + I²C + OLED recover reliably.
- [ ] **Set up & validate Wattmeter / Logger rig:** Flash [`arduino/ina219_diag`](arduino/ina219_diag/ina219_diag.ino) and [`arduino/wattmeter_logger`](arduino/wattmeter_logger/wattmeter_logger.ino) onto the Seeeduino V4.3 + DFRobot INA219 (`SEN0291`), verify serial CSV output (`timestamp_ms, bus_voltage_mV, current_mA, power_mW`), and record instrument model, range, resolution, sample rate, shunt value, and any measurement-induced voltage drop.
- [ ] **Set up Experiment C latency probe:** Connect logic analyzer / oscilloscope / secondary MCU counter ([`arduino/latency_probe`](arduino/latency_probe/latency_probe.ino) with Seeeduino set to `3.3 V`) to `GP15` (or input trigger) + the GPIO timing-marker pin to measure end-to-end latency and supply droop.

---

## 3. Experimental Runs & Acceptance Testing

- [ ] **Steady-state power characterization (`B0`–`B3` + `Off`):**
  - Collect **3 independent ≥ 30 s observations** per available state (`Active`, `Idle`, `Sleep`) for each build `B0`–`B3` using an identical OLED image and brightness when the display is on.
  - Measure physical `OFF` current separately with USB/debug cables removed (or report "below instrument resolution" with numerical resolution).
- [ ] **Experiment A — State behavior & recovery:**
  - Verify `10 s ± 1 s` (`Active -> Idle`) and `60 s ± 1 s` from last valid input (`Idle -> Sleep`).
  - Test edge cases: centered joystick noise immunity in `Idle`, held `GP15` button past `60 s`, input arriving at the `60 s` sleep transition, and wake button press consumption (no unintended pause/menu action).
  - Execute **30 consecutive Sleep/Wake cycles** on battery power and **10 physical Off/On cycles**; log all passes, failures, and RAM state/score/position recovery.
- [ ] **Experiment B — Repeatable 10-minute usage cycle (`B0`–`B3`):**
  - Run **3 complete 600 s cycles per build** (`12` runs total) using the deterministic replay trace (`0–120 s` active, `120–480 s` silent with physical button wake at `480 s`, `480–600 s` active).
  - Record actual state dwell times (`~250 s Active`, `~50 s Idle`, `~300 s Sleep` for `B3`).
  - Evaluate engineering targets (`B3` Sleep power ≥ 50% below `B0` paused/inactive; `B3` cycle energy ≥ 30% below `B0`). If missed, identify the dominant load and test at least one corrective change.
- [ ] **Experiment C — Transition latency & supply behavior:**
  - Capture **≥ 10 button-wake latency samples** (target `≤ 500 ms` incl. debounce) and **≥ 10 input-response latency samples** (target `≤ 100 ms`), reporting max observed latency and method resolution.
  - Check supply voltage for droop or brownout resets during startup, wake, and display refresh.

---

## 4. Quantitative Analysis & Figure Generation

- [ ] **Create Python analysis scripts:** Parse raw CSV traces in `data/` and compute:
  - Sampled energy $E = \sum V_i I_i \Delta t_i$, $P_{\text{avg}} = E/T$, and $I_{\text{avg}} = \sum I_i \Delta t_i / T$ (or explicitly labeled state-based $E \approx \sum P_{\text{state}} t_{\text{state}}$ if continuous traces are unavailable).
  - Individual (`B1`, `B2`) and combined (`B3`) relative savings $\text{Savings} = 100 (E_{\text{ref}} - E_{\text{opt}}) / E_{\text{ref}}$ without adding percentages independently.
  - Battery-life **estimates** (labeled as estimates) for continuous gameplay and the 10-minute usage cycle, documenting pack capacity, voltage, derating, regulator efficiency, cutoff, and standby assumptions.
  - Break-even sleep duration $T_{\text{BE}} = E_{\text{overhead}} / (P_{\text{reference}} - P_{\text{sleep}})$ or an uncertainty-based bound if wake overhead cannot be resolved.
- [ ] **Generate required report figures:**
  - State current/power comparison across `B0`–`B3`.
  - `B0`–`B3` 10-minute cycle energy & savings comparison.
  - Representative current/power timeline (or clearly labeled state-based profile).
  - Wake and input-response latency timing evidence.

---

## 5. Documentation, Archiving & Final Deliverables

- [ ] **Hardware documentation package:** Final wiring/power diagram, measurement connection diagram, GPIO map, board/display IDs, full component list, supply ratings, and off-switch placement.
- [ ] **Source archive, git tags & README:**
  - Tag untouched original (`v0-original` on `main` `f06f3b9`) and create `.zip` archive if needed.
  - Tag final `B0`–`B3` codebase (`v1.0-final`) and update [`README.md`](README.md) with SDK/toolchain versions, dependencies, wiring, build/flash steps, and experiment reproduction instructions.
- [ ] **Raw evidence bundle:** Organize CSV measurements/traces with units and timestamps, analysis scripts/spreadsheets, latency records, repeated-run tables, RAM state-duration logs, 30-cycle & 10-cycle recovery logs, and any failure logs.
- [ ] **Final report:** Write **6–8 pages** (excluding references/appendices) covering objective, hardware, state machine, implementation, baseline fairness, measurement methods, results, limitations, and conclusions.
- [ ] **Demonstration:** Prepare **5–7 minute** presentation + live demo or backup video (gameplay, 10 s `Idle`, 60 s `Sleep`, button wake, preserved state, physical `Off`, battery operation without USB) including one results slide.

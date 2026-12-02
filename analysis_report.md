# Pixel Eater — Quantitative Power & Performance Data Analysis

This report synthesizes all hardware measurements collected in [`data/`](data/) across pre-test rig calibration, steady-state characterization (`B0`–`B3` + physical `Off`), Experiment A (state timing, edge cases, and endurance), Experiment B (10-minute repeatable usage cycle), and Experiment C (wake/input latency and supply voltage stability). All numbers and plots below were generated programmatically by [`scripts/analyze_data.py`](scripts/analyze_data.py).

---

## 1. Executive Summary & Engineering Target Verification

| Metric | B0 (Ref) | B1 (Display) | B2 (CPU Sleep) | B3 (Combined) | Target / Requirement |
|---|---|---|---|---|---|
| **Active Power ($P_{\text{active}}$)** | 114.29 mW (25.10 mA) | 113.57 mW (24.90 mA) | 102.56 mW (22.55 mA) | 102.51 mW (22.48 mA) | Baseline reference |
| **Idle Power ($P_{\text{idle}}$)** | 114.49 mW (25.30 mA) | 104.60 mW (22.96 mA) | 42.59 mW (9.26 mA) | 32.25 mW (7.00 mA) | Document individual savings |
| **Sleep Power ($P_{\text{sleep}}$)** | N/A | N/A | 16.25 mW (3.50 mA) | **4.66 mW (1.00 mA)** | **>= 50% below B0 Idle -> PASS (95.9% drop)** |
| **10-Min Cycle Energy ($E_{\text{cycle},600\text{s}}$)** | 68.99 J (ref) | 64.56 J (6.4% saved) | 35.90 J (48.0% saved) | 31.80 J (53.9% saved) | **>= 30% below B0 -> PASS (53.9% drop)** |
| **10-Min Avg Power ($P_{\text{avg,cycle}}$)** | 114.99 mW | 107.61 mW | 59.83 mW | 53.00 mW | Whole-device VSYS average |
| **Wake Latency ($t_{\text{wake}}$)** | N/A | N/A | Not logged | **57.33 ms mean / 57.71 ms max** | **<= 500 ms -> PASS** |
| **Input Latency ($t_{\text{input}}$)** | Not logged | Not logged | Not logged | **33.31 ms mean / 52.35 ms max** | **<= 100 ms -> PASS** |
| **Est. Cycle Battery Life (3xAA, 2500 mAh, 0.85 derate)** | 83.2 hrs | 88.9 hrs | 159.8 hrs | 180.4 hrs | Quantitative estimate |

- **Combined vs. Individual Savings (Non-Additive Check):** Turning off the OLED alone (`B1`) reduces 10-minute cycle energy by **6.4%**, while CPU light/dormant sleep alone (`B2`) reduces it by **48.0%**. Combining both (`B3`) saves **53.9%** (rather than summing `6.4% + 48.0%`), matching physical expectation since OLED savings and CPU sleep act orthogonally over different load fractions.
- **Active-Mode WFE Benefit:** Because `B2` and `B3` pace the 30 Hz `ACTIVE` superloop with `best_effort_wfe_or_timeout()` instead of `tight_loop_contents()`, even steady `Active` power drops from **114.29 mW** (`B0`) / **113.57 mW** (`B1`) down to **102.56 mW** (`B2`) / **102.51 mW** (`B3`) (~10.3% reduction during gameplay).

---

## 2. Measurement Boundary, Rig Calibration & Pre-Processing Audit

- **Measurement Boundary:** Series `INA219` (`DFRobot SEN0291`, address `0x45`, `R010 = 0.010 Ω` shunt) inline between the `3×AA` battery pack + mechanical `SPST` off switch and Raspberry Pi Pico `Pin 39 (VSYS)`. All downstream loads (`RP2040`, `RT6150B` buck-boost regulator, `SSD1306` OLED on `3V3 OUT`, joystick potentiometer divider on `3V3 OUT`, pull-ups) are included; Pico USB and SWD debug cables were disconnected during all power runs.
- **Instrument Resolution & Uncertainty:** `BRNG = 16 V`, `PGA = ±40 mV`, `12-bit × 8` hardware averaging, sampled at `20 Hz` (`50 ms` period). Current resolution is **`1.00 mA/LSB`** (`10 µV / 0.010 Ω`), yielding `~4.6–4.7 mW` power steps at `~4.6 V`. Maximum active shunt voltage drop observed in calibration (`28 mA`) is `0.280 mV` (`0.006%` of `VSYS`).
- **Experiment B `t0` Alignment:** All four `run1` files begin directly at switch-on `t0`. All `run2` and `run3` files contain setup/switch-reset rows prior to `# EVENT power_on t0_ms=...` and were trimmed to `t >= t0` (and truncated/interpolated at `600.0 s`, except `b3_cycle_run2.csv` which ended cleanly at `599.20 s`).

<details>
<summary>Steady-State Pre-Processing & Trimming Audit (All 33 Files)</summary>

| File | Raw Rows (Span) | Trimmed Rows (Span) | Window Used | Trimming Action |
|---|---:|---:|---|---|
| `off_run1.csv` | 745 (37.20 s) | 745 (37.20 s) | `0.00–37.20 s` | full trace clean (no trim) |
| `off_run2.csv` | 1181 (59.00 s) | 1181 (59.00 s) | `0.00–59.00 s` | full trace clean (no trim) |
| `off_run3.csv` | 643 (32.10 s) | 643 (32.10 s) | `0.00–32.10 s` | full trace clean (no trim) |
| `b0_active_run1.csv` | 815 (40.70 s) | 815 (40.70 s) | `0.00–40.70 s` | full trace clean (no trim) |
| `b0_active_run2.csv` | 681 (34.00 s) | 681 (34.00 s) | `0.00–34.00 s` | full trace clean (no trim) |
| `b0_active_run3.csv` | 600 (29.95 s) | 600 (29.95 s) | `0.00–29.95 s` | full trace clean (no trim) |
| `b0_idle_run1.csv` | 1192 (60.40 s) | 601 (30.00 s) | `30.40–60.40 s` | isolated post-gap tail after 0.90 s gap (from 30.40 s) |
| `b0_idle_run2.csv` | 709 (35.40 s) | 709 (35.40 s) | `0.00–35.40 s` | full trace clean (no trim) |
| `b0_idle_run3.csv` | 600 (29.95 s) | 600 (29.95 s) | `0.00–29.95 s` | full trace clean (no trim) |
| `b1_active_run1.csv` | 796 (39.75 s) | 759 (37.90 s) | `1.85–39.75 s` | trimmed V<1500 mV + 1 s guard (to 1.85 s) |
| `b1_active_run2.csv` | 642 (32.05 s) | 642 (32.05 s) | `0.00–32.05 s` | full trace clean (no trim) |
| `b1_active_run3.csv` | 684 (34.15 s) | 684 (34.15 s) | `0.00–34.15 s` | full trace clean (no trim) |
| `b1_idle_run1.csv` | 600 (29.95 s) | 600 (29.95 s) | `0.00–29.95 s` | full trace clean (no trim) |
| `b1_idle_run2.csv` | 600 (29.95 s) | 600 (29.95 s) | `0.00–29.95 s` | full trace clean (no trim) |
| `b1_idle_run3.csv` | 608 (30.35 s) | 608 (30.35 s) | `0.00–30.35 s` | full trace clean (no trim) |
| `b2_active_run1.csv` | 944 (47.15 s) | 654 (32.65 s) | `14.50–47.15 s` | trimmed V<1500 mV + 1 s guard (to 14.50 s) |
| `b2_active_run2.csv` | 768 (38.35 s) | 768 (38.35 s) | `0.00–38.35 s` | full trace clean (no trim) |
| `b2_active_run3.csv` | 653 (32.60 s) | 653 (32.60 s) | `0.00–32.60 s` | full trace clean (no trim) |
| `b2_idle_run1.csv` | 1134 (69.85 s) | 600 (29.95 s) | `39.90–69.85 s` | trimmed pre-settled samples outside [7, 12] mA (to 24.75 s); isolated post-gap tail after 13.25 s gap (from 39.90 s) |
| `b2_idle_run2.csv` | 932 (46.55 s) | 654 (32.65 s) | `13.90–46.55 s` | trimmed pre-settled samples outside [7, 12] mA (to 13.90 s) |
| `b2_idle_run3.csv` | 878 (43.85 s) | 640 (31.95 s) | `11.90–43.85 s` | trimmed pre-settled samples outside [7, 12] mA (to 11.90 s) |
| `b2_sleep_run1.csv` | 1235 (100.95 s) | 601 (30.00 s) | `70.95–100.95 s` | trimmed pre-settled samples outside [2, 6] mA (to 16.05 s); isolated post-gap tail after 39.30 s gap (from 70.95 s) |
| `b2_sleep_run2.csv` | 601 (30.00 s) | 601 (30.00 s) | `0.00–30.00 s` | full trace clean (no trim) |
| `b2_sleep_run3.csv` | 1039 (51.90 s) | 1039 (51.90 s) | `0.00–51.90 s` | full trace clean (no trim) |
| `b3_active_run1.csv` | 792 (39.55 s) | 739 (36.90 s) | `2.65–39.55 s` | trimmed V<1500 mV + 1 s guard (to 2.65 s) |
| `b3_active_run2.csv` | 666 (33.25 s) | 666 (33.25 s) | `0.00–33.25 s` | full trace clean (no trim) |
| `b3_active_run3.csv` | 722 (36.05 s) | 722 (36.05 s) | `0.00–36.05 s` | full trace clean (no trim) |
| `b3_idle_run1.csv` | 1071 (53.50 s) | 610 (30.45 s) | `23.05–53.50 s` | trimmed pre-settled samples outside [6, 8] mA (to 23.05 s) |
| `b3_idle_run2.csv` | 859 (42.90 s) | 637 (31.80 s) | `11.10–42.90 s` | trimmed pre-settled samples outside [6, 8] mA (to 11.10 s) |
| `b3_idle_run3.csv` | 866 (43.25 s) | 649 (32.40 s) | `10.85–43.25 s` | trimmed pre-settled samples outside [6, 8] mA (to 10.85 s) |
| `b3_sleep_run1.csv` | 1249 (74.45 s) | 601 (30.00 s) | `44.45–74.45 s` | trimmed pre-settled samples outside [1, 2] mA (to 15.55 s); isolated post-gap tail after 12.10 s gap (from 44.45 s) |
| `b3_sleep_run2.csv` | 600 (29.95 s) | 600 (29.95 s) | `0.00–29.95 s` | full trace clean (no trim) |
| `b3_sleep_run3.csv` | 615 (30.70 s) | 615 (30.70 s) | `0.00–30.70 s` | full trace clean (no trim) |

</details>

---

## 3. Steady-State Power Characterization (`B0`–`B3` + Physical `Off`)

| Build | State | Mean $V_{\text{bus}}$ (mV) | Mean Current (mA) | Run SD (mA) | Current Range (mA) | Mean Power (mW) | Run SD (mW) | Power Range (mW) |
|---|---|---:|---:|---:|---|---:|---:|---|
| `Off (Mechanical Switch)` | `Off` | 90.9 | < 1.00* (raw -1.00) | 0.00 | [-1.00..-1.00] | < 4.65* (raw -0.09) | 0.00 | [-0.09..-0.09] |
| `B0 (Reference)` | `Active` | 4553.1 | 25.10 | 0.34 | [23.00..30.00] | 114.29 | 1.88 | [104.07..137.91] |
| `B0 (Reference)` | `Idle` | 4524.7 | 25.30 | 0.02 | [23.00..28.00] | 114.49 | 0.06 | [103.89..126.92] |
| `B1 (Display Gating)` | `Active` | 4560.2 | 24.90 | 0.18 | [22.00..30.00] | 113.57 | 0.62 | [100.52..137.79] |
| `B1 (Display Gating)` | `Idle` | 4556.8 | 22.96 | 0.01 | [22.00..23.00] | 104.60 | 0.02 | [100.17..104.81] |
| `B2 (CPU Sleep)` | `Active` | 4548.5 | 22.55 | 0.07 | [20.00..28.00] | 102.56 | 0.40 | [90.58..127.37] |
| `B2 (CPU Sleep)` | `Idle` | 4596.6 | 9.26 | 0.01 | [7.00..12.00] | 42.59 | 0.07 | [32.12..55.26] |
| `B2 (CPU Sleep)` | `Sleep` | 4640.7 | 3.50 | 0.01 | [2.00..6.00] | 16.25 | 0.05 | [9.26..27.87] |
| `B3 (Combined)` | `Active` | 4559.5 | 22.48 | 0.05 | [20.00..29.00] | 102.51 | 0.06 | [90.82..131.69] |
| `B3 (Combined)` | `Idle` | 4609.4 | 7.00 | 0.00 | [6.00..7.00] | 32.25 | 0.02 | [27.63..32.32] |
| `B3 (Combined)` | `Sleep` | 4652.9 | 1.00 | 0.00 | [1.00..2.00] | 4.66 | 0.00 | [4.65..9.29] |

\* *Physical `Off` Note:* With the mechanical `SPST` switch open, `INA219` reads a steady `1-LSB` negative zero offset (`-1.00 mA`, `V_bus = 89–93 mV`), matching the pre-test calibration note in [`ina219_diag_notes.txt`](data/rig_calibration/ina219_diag_notes.txt). Physical `Off` current is therefore **below instrument resolution (< 1.00 mA)**.

### Component-Level Savings Attribution (Steady-State)
- **OLED Display-Off (`0xAE`) Savings:**
  - In CPU-awake `Idle` (`B0` -> `B1`): **9.88 mW** (`-8.6%` power; `2.35 mA` / `-9.3%` current).
  - In light-sleep `Idle` (`B2` -> `B3`): **10.34 mW** (`2.27 mA`).
  - In dormant `Sleep` (`B2` -> `B3`): **11.59 mW** (`2.50 mA`).
  - Across all three baselines, disabling the SSD1306 panel via `0xAE` consistently saves **~2.3–2.5 mA (~10–12 mW)**.
- **CPU Light Sleep (`40 ms` WFE/sleep in `Idle`):** Drops CPU+system draw by **71.90 mW** (`B0` -> `B2` with OLED on) and **72.36 mW** (`B1` -> `B3` with OLED off).
- **RP2040 Dormant Mode (`Idle` -> `Sleep`):** Drops remaining system draw by an additional **26.34 mW** (`B2`) and **27.59 mW** (`B3`), reaching **4.66 mW (`1.00 mA`)** total whole-device sleep draw (**95.9% below `B0` Idle**, **95.9% below `B0` Active**).

<details>
<summary>Per-Run Steady-State Breakdown (All 33 Runs)</summary>

| File | Mean $V_{\text{bus}}$ (mV) | Mean $I$ (mA) | Min–Max $I$ (mA) | Mean $P$ (mW) | Min–Max $P$ (mW) |
|---|---:|---:|---|---:|---|
| `off_run1.csv` | 89.2 | -1.00 | [-1.00..-1.00] | -0.09 | [-0.09..-0.09] |
| `off_run2.csv` | 90.5 | -1.00 | [-1.00..-1.00] | -0.09 | [-0.09..-0.09] |
| `off_run3.csv` | 93.0 | -1.00 | [-1.00..-1.00] | -0.09 | [-0.09..-0.09] |
| `b0_active_run1.csv` | 4569.3 | 25.49 | [23.00..30.00] | 116.46 | [104.72..137.91] |
| `b0_active_run2.csv` | 4551.3 | 24.85 | [23.00..28.00] | 113.11 | [104.35..127.82] |
| `b0_active_run3.csv` | 4538.6 | 24.96 | [23.00..28.00] | 113.31 | [104.07..127.48] |
| `b0_idle_run1.csv` | 4525.4 | 25.29 | [23.00..28.00] | 114.47 | [103.89..126.92] |
| `b0_idle_run2.csv` | 4525.0 | 25.29 | [23.00..27.00] | 114.44 | [103.98..122.39] |
| `b0_idle_run3.csv` | 4523.7 | 25.32 | [23.00..28.00] | 114.56 | [103.89..126.81] |
| `b1_active_run1.csv` | 4574.1 | 24.80 | [22.00..30.00] | 113.46 | [100.52..137.79] |
| `b1_active_run2.csv` | 4557.8 | 24.79 | [23.00..29.00] | 113.02 | [104.54..132.38] |
| `b1_active_run3.csv` | 4548.6 | 25.12 | [23.00..30.00] | 114.25 | [104.35..136.47] |
| `b1_idle_run1.csv` | 4557.0 | 22.95 | [22.00..23.00] | 104.58 | [100.25..104.81] |
| `b1_idle_run2.csv` | 4557.0 | 22.96 | [22.00..23.00] | 104.61 | [100.25..104.81] |
| `b1_idle_run3.csv` | 4556.3 | 22.96 | [22.00..23.00] | 104.62 | [100.17..104.81] |
| `b2_active_run1.csv` | 4555.6 | 22.61 | [20.00..28.00] | 102.99 | [90.90..127.37] |
| `b2_active_run2.csv` | 4549.2 | 22.47 | [20.00..26.00] | 102.21 | [90.82..118.38] |
| `b2_active_run3.csv` | 4540.7 | 22.57 | [20.00..28.00] | 102.47 | [90.58..126.92] |
| `b2_idle_run1.csv` | 4595.9 | 9.25 | [7.00..11.00] | 42.54 | [32.12..50.65] |
| `b2_idle_run2.csv` | 4597.1 | 9.28 | [7.00..12.00] | 42.66 | [32.12..55.26] |
| `b2_idle_run3.csv` | 4596.9 | 9.26 | [7.00..12.00] | 42.57 | [32.12..55.12] |
| `b2_sleep_run1.csv` | 4638.1 | 3.51 | [2.00..6.00] | 16.30 | [9.26..27.87] |
| `b2_sleep_run2.csv` | 4640.7 | 3.49 | [2.00..6.00] | 16.20 | [9.27..27.87] |
| `b2_sleep_run3.csv` | 4643.2 | 3.50 | [2.00..6.00] | 16.25 | [9.27..27.87] |
| `b3_active_run1.csv` | 4572.8 | 22.43 | [20.00..28.00] | 102.58 | [91.14..128.60] |
| `b3_active_run2.csv` | 4558.0 | 22.48 | [20.00..28.00] | 102.48 | [90.98..127.48] |
| `b3_active_run3.csv` | 4547.9 | 22.53 | [20.00..29.00] | 102.48 | [90.82..131.69] |
| `b3_idle_run1.csv` | 4605.7 | 7.00 | [6.00..7.00] | 32.23 | [27.63..32.26] |
| `b3_idle_run2.csv` | 4610.2 | 7.00 | [6.00..7.00] | 32.25 | [27.65..32.29] |
| `b3_idle_run3.csv` | 4612.2 | 7.00 | [6.00..7.00] | 32.26 | [27.68..32.32] |
| `b3_sleep_run1.csv` | 4648.3 | 1.00 | [1.00..2.00] | 4.66 | [4.65..9.29] |
| `b3_sleep_run2.csv` | 4653.3 | 1.00 | [1.00..1.00] | 4.65 | [4.65..4.66] |
| `b3_sleep_run3.csv` | 4657.0 | 1.00 | [1.00..1.00] | 4.66 | [4.65..4.66] |

</details>

![Steady-State Power & Current Comparison](figures/steady_state_power_comparison.png)

---

## 4. Experiment A — State Transitions, Edge Cases & Endurance

### Part A1 — Diagnostic RAM Transition Log (`POWER_BUILD=3`)
- Verified exact `power_mgr` timer thresholds in [`part_a1_diag_log.txt`](data/exp_a/part_a1_diag_log.txt): `ACTIVE -> IDLE (INACTIVITY_10S)` occurred at **`10,032 ms`** (`10.03 s`, target `10 s ± 1 s`), and `IDLE -> SLEEP (INACTIVITY_60S)` occurred **`49,978 ms`** later (**`60,010 ms` = `60.01 s`** from last valid input, target `60 s ± 1 s`).
- Subsequent transitions verified wake via `BUTTON` (`SLEEP -> ACTIVE`, `wakes=2`), wake via `JOYSTICK` (`IDLE -> ACTIVE`), and repeated `10 s` / `60 s` inactivity timeouts across `9` logged transitions with zero anomalies.

### Part A2 — Battery-Only Edge Cases & Endurance Checklist

| Category | Items Passed | Total | Key Verified Observations |
|---|---:|---:|---|
| Timing Thresholds | **2** | 2 | 10 s Active->Idle & 60 s Idle->Sleep confirmed on battery |
| Edge-Case Checklist | **5** | 5 | Joystick wake from Idle, centered noise immunity, held GP15 past 60 s, 60 s boundary race, wake press consumed cleanly |
| Consecutive Sleep/Wake Cycles | **30** | 30 | 30/30 wakes on battery with USB unplugged; score=7 & game position/dots preserved every cycle |
| Physical Off/On Cycles | **10** | 10 | 10/10 clean cold boots & SSD1306 I2C recovery after 3 s switch OFF |

---

## 5. Experiment B — Repeatable 10-Minute Usage Cycle (`B0`–`B3`)

### Build-Level Summary (Mean of 3 Independent 600 s Runs per Build)

| Build | Mean $E_{\text{cycle},600\text{s}}$ (J) | SD (J) | Min–Max (J) | Energy (mWh) | Avg Power (mW) | Avg Current (mA) | Savings vs. B0 | Observed Dwell (Active / Idle / Sleep) |
|---|---:|---:|---|---:|---:|---:|---:|---|
| `B0 (Reference)` | 68.99 | 0.36 | [68.58..69.24] | 19.16 | 114.99 | 25.88 | 0.0% (ref) | 132.7 s / 467.3 s / 0.0 s |
| `B1 (Display Gating)` | 64.56 | 0.88 | [63.80..65.53] | 17.93 | 107.61 | 23.99 | **6.4%** | 169.1 s / 430.9 s / 0.0 s |
| `B2 (CPU Sleep)` | 35.90 | 0.03 | [35.87..35.92] | 9.97 | 59.83 | 13.17 | **48.0%** | 250.0 s / 50.0 s / 300.0 s |
| `B3 (Combined)` | 31.80 | 0.07 | [31.72..31.84] | 8.83 | 53.00 | 11.72 | **53.9%** | 249.8 s / 50.0 s / 300.0 s |

- **Target Verification:** `B3` achieves **`53.9%`** whole-cycle energy savings relative to `B0` (`31.80 J` vs. `68.99 J`), exceeding the `>= 30%` target by **`23.9` percentage points**.
- **Observed Dwell Times & Post-480 s Wake Anomaly (`B0` & `B1`):**
  - **`B2` & `B3` (6/6 runs):** Every run transitioned `Active -> Idle` at `~130.0–130.1 s`, `Idle -> Sleep` at `~180.0–180.1 s`, and woke immediately at `480.05 s` to execute `Active Phase 2` through `600.0 s` (observed dwell **`~250.0 s` Active / `~50.0 s` Idle / `~300.0 s` Sleep**).
  - **`B1` (Display Gating):** All 3 runs entered `Idle` (`OLED OFF`, `~23.1 mA`) cleanly at `130.05 s`. However, only `b1_cycle_run2.csv` resumed `Active Phase 2` near `480 s` (waking at **`484.50 s`**, yielding `245.55 s` Active / `354.45 s` Idle); `b1_cycle_run1.csv` remained in `Idle` until **`598.45 s`** and `b1_cycle_run3.csv` remained in `Idle` through `600.0 s`.
  - **`B0` (Reference):** All 3 runs entered `PAUSE` (`~25.7 mA`) near `130 s`, with `b0_cycle_run2.csv` resuming `Active` gameplay (`> 26.0 mA`) at `~593 s` while `run1` and `run3` stayed in `PAUSE` through `600 s`.
  - **Sensitivity Impact:** Because `B1` `run1`/`run3` remained in `OLED OFF` `Idle` during `480–600 s` (`~13.7 mW` below `Active`), the 3-run `B1` raw average slightly overstates `B1` savings (`6.4%`) compared to `b1_cycle_run2` alone (`65.53 J`, or `5.0%` savings vs. `B0`). On `B0`, `Active` vs. `PAUSE` differs by only `~2–3 mW` (`< 0.5%` over `120 s`), so `B3`'s **`53.9%`** savings hold conservatively even under full `480–600 s` protocol normalization.

### Sanity Cross-Check: Direct Waveform Integration vs. Steady-State Reconstruction
Comparing direct trapezoidal trace integration ($E_{\text{trace}}$) against state-based reconstruction ($E_{\text{state}} \approx \sum P_{\text{state}} t_{\text{state}}$ using Section 3 steady-state powers and observed dwell times):

| Build | Direct Trace $E_{\text{cycle},600\text{s}}$ (J) | State-Based $\sum P_{\text{state}} t_{\text{state}}$ (J) | Residual $\Delta E$ (%) | Explanation |
|---|---:|---:|---:|---|
| `B0` | 68.99 | 68.67 | +0.5% | Static-scene steady-state vs. continuous 30 Hz replay (`tight_loop_contents` keeps CPU busy in both) |
| `B1` | 64.56 | 64.28 | +0.4% | Static-scene steady-state vs. continuous 30 Hz replay (`tight_loop_contents` keeps CPU busy in both) |
| `B2` | 35.90 | 32.65 | +9.1% | Steady-state Active stayed mostly static/WFE (~102.5 mW), while Exp B 30 Hz animation drives 400 kHz I2C OLED updates (~26.2 ms/frame, ~114 mW) |
| `B3` | 31.80 | 28.61 | +10.0% | Steady-state Active stayed mostly static/WFE (~102.5 mW), while Exp B 30 Hz animation drives 400 kHz I2C OLED updates (~26.2 ms/frame, ~114 mW) |

<details>
<summary>Per-Run Experiment B Breakdown (All 12 Runs)</summary>

| File | Pre-`t0` Rows Trimmed | Observed Span (s) | $E_{\text{obs}}$ (J) | $E_{600\text{s}}$ (J) | $P_{\text{avg}}$ (mW) | $I_{\text{avg}}$ (mA) | $t_{\text{idle}}$ / $t_{\text{sleep}}$ / $t_{\text{wake}}$ (s) |
|---|---:|---:|---:|---:|---:|---:|---|
| `b0_cycle_run1.csv` | 0 | 600.00 | 69.24 | 69.24 | 115.40 | 25.89 | 130.00 / N/A / None (remained Idle) |
| `b0_cycle_run2.csv` | 544 | 600.00 | 69.16 | 69.16 | 115.27 | 25.94 | 131.00 / N/A / 593.00 |
| `b0_cycle_run3.csv` | 74 | 600.00 | 68.58 | 68.58 | 114.30 | 25.81 | 130.00 / N/A / None (remained Idle) |
| `b1_cycle_run1.csv` | 0 | 600.00 | 64.36 | 64.36 | 107.26 | 23.81 | 130.05 / N/A / 598.45 |
| `b1_cycle_run2.csv` | 628 | 600.00 | 65.53 | 65.53 | 109.22 | 24.37 | 130.05 / N/A / 484.50 |
| `b1_cycle_run3.csv` | 279 | 600.00 | 63.80 | 63.80 | 106.34 | 23.78 | 130.05 / N/A / None (remained Idle) |
| `b2_cycle_run1.csv` | 0 | 600.00 | 35.87 | 35.87 | 59.78 | 13.13 | 130.10 / 180.10 / 480.05 |
| `b2_cycle_run2.csv` | 646 | 600.00 | 35.90 | 35.90 | 59.84 | 13.18 | 130.10 / 180.05 / 480.05 |
| `b2_cycle_run3.csv` | 458 | 600.00 | 35.92 | 35.92 | 59.87 | 13.20 | 130.10 / 180.10 / 480.05 |
| `b3_cycle_run1.csv` | 0 | 600.00 | 31.72 | 31.72 | 52.87 | 11.85 | 130.10 / 180.05 / 480.05 |
| `b3_cycle_run2.csv` | 348 | 599.20 | 31.80 | 31.84 | 53.07 | 11.65 | 130.10 / 180.10 / 480.05 |
| `b3_cycle_run3.csv` | 608 | 600.00 | 31.84 | 31.84 | 53.07 | 11.66 | 130.10 / 180.10 / 480.05 |

</details>

![Experiment B Cycle Energy & Savings](figures/exp_b_cycle_energy_and_savings.png)

![Experiment B Timeline Overlay](figures/exp_b_power_timeline_overlay.png)

---

## 6. Battery-Life Estimates & Break-Even Sleep Duration ($T_{\text{BE}}$)

### Battery-Life Estimates (Labeled Estimates, Not Demonstrated Runtime)
- **Assumed Pack & Boundary:** `3xAA` alkaline pack with nominal capacity $C_{\text{nom}} = 2500\text{ mAh}$ at $V_{\text{nom}} = 4.5\text{ V}$ ($E_{\text{batt}} = 11.25\text{ Wh} = 40,500\text{ J}$), multiplied by derating factor $\eta_{\text{derate}} = 0.85$ (usable energy = **`9.562 Wh`** / **`2125 mAh`**, accounting for Pico `RT6150B` buck-boost regulator conversion efficiency, cell voltage droop under load, and cutoff; multi-month shelf self-discharge is excluded).

| Build | Continuous Active $I_{\text{avg}}$ (mA) | Est. Continuous Gameplay Life (h) | 10-Min Cycle $P_{\text{avg}}$ (mW) | Est. 10-Min Cycle Life (h) | Est. Full 10-Min Cycles | Gain vs. B0 Cycle |
|---|---:|---:|---:|---:|---:|---:|
| `B0 (Reference)` | 25.10 | **84.7 h** | 114.99 | **83.2 h** | 499 | 1.00x |
| `B1 (Display Gating)` | 24.90 | **85.3 h** | 107.61 | **88.9 h** | 533 | 1.07x |
| `B2 (CPU Sleep)` | 22.55 | **94.2 h** | 59.83 | **159.8 h** | 959 | 1.92x |
| `B3 (Combined)` | 22.48 | **94.5 h** | 53.00 | **180.4 h** | 1,082 | 2.17x |

*Note:* Under continuous active gameplay, `B3` lasts ~`94.5 h` (vs. `84.7 h` for `B0`, thanks to `WFE` idle-tick pacing). Under the intermittent 10-minute usage cycle, `B3` extends estimated battery life from **`83.2 h`** (`B0`) to **`180.4 h`** (**`2.17×`** longer).

### Break-Even Sleep Duration ($T_{\text{BE}}$)
- **Transition Overhead Resolution:** At `20 Hz` (`50 ms` sample interval, `8-sample` INA219 averaging), `IDLE -> SLEEP` entry (`180.00 -> 180.05 s`) shows zero positive power spike, and the single `50 ms` wake bin (`480.05 s` in `B3`, mean `120.05 mW`, max `125.92 mW`) falls inside normal active I²C-redraw variance (`21–30 mA`). Thus, sub-millijoule wake transition energy $E_{\text{overhead}}$ cannot be cleanly separated from steady-state frame rendering using `20 Hz` wattmeter data alone.
- **Uncertainty-Based Upper Bound:** Combining Experiment C's `4 µs`-resolved max wake latency ($t_{\text{wake,max}} = 57.712\text{ ms}$) with the highest instantaneous power observed across `B3` traces ($P_{\text{peak}} = 136.47\text{ mW}$) yields a conservative upper bound relative to remaining in `B3 Idle` ($P_{\text{idle}} = 32.25\text{ mW}$, $P_{\text{sleep}} = 4.66\text{ mW}$, $\Delta P = 27.59\text{ mW}$):
  - *Conservative full-wake bound:* $E_{\text{overhead,max}} \le (P_{\text{peak}} - P_{\text{idle}}) \cdot t_{\text{wake,max}} = 6.01\text{ mJ} \implies T_{\text{BE}} \le \mathbf{218\text{ ms}}$ (`0.218 s`).
  - *Differential wake-only bound (excluding the `~26.3 ms` OLED I²C redraw also required when waking from `Idle`):* $t_{\text{extra}} \approx 31.0\text{ ms} \implies E_{\text{overhead,extra}} \le 3.23\text{ mJ} \implies T_{\text{BE}} \le \mathbf{117\text{ ms}}$.
  - Relative to `B0` reference idle power (`114.49 mW`), $T_{\text{BE}} \le \mathbf{72\text{ ms}}$. In every formulation, the break-even sleep duration is well under **`0.25 s`** — negligible compared to the `60 s` inactivity threshold and `300 s` sleep segment.

---

## 7. Experiment C — Transition Latency & Supply Voltage Stability (`B3`)

### Wake & Input-Response Latency (`latency_probe.ino`, 4 us Resolution)

| Measurement | Samples ($n$) | Min (ms) | Mean (ms) | Median (ms) | SD (ms) | Max (ms) | Target | Status |
|---|---:|---:|---:|---:|---:|---:|---|---|
| **Wake End-to-End (`GP15` fall -> OLED `I2C` done)** | 10 | 57.104 | **57.326** | 57.246 | 0.204 | **57.712** | <= 500 ms | **PASS** |
| Wake Display Render + `I2C` Transfer (`GP14` pulse) | 10 | 26.320 | 26.325 | 26.324 | 0.008 | 26.344 | Sub-component | — |
| Implied ROSC Wake + Clocks + 20 ms Debounce | 10 | 30.780 | 31.001 | 30.926 | 0.198 | 31.368 | Sub-component | — |
| **Input-Response Latency (All Logged Samples 17–27)** | 11 | 26.160 | **33.309** | 26.172 | 12.225 | **52.348** | <= 100 ms | **PASS** |
| Input Response — Single-Frame Redraw (`1 × ssd1306_show`) | 8 | 26.160 | 26.171 | 26.172 | 0.005 | 26.176 | Normal `PLAY` move | — |
| Input Response — Two-Frame Screen Change (`2 × ssd1306_show`) | 3 | 52.340 | 52.344 | 52.344 | 0.004 | 52.348 | Mode toggle (`START`/`PAUSE`) | — |

- **Why Two Input Latency Modes Occur:** A single 1024-byte `ssd1306_show()` flush over 400 kHz I²C takes **`~26.17 ms`**. When a button input triggers a screen transition (e.g., `PLAY -> PAUSE` or `START -> PLAY` in `main.c`), `display_dirty` remains `true` for the next 30 Hz frame so both the old-tick redraw and the new screen redraw complete before `GP14` clears (`~52.34 ms`, still nearly **2× below** the `100 ms` target). Note that [`input_latency_b3.csv`](data/exp_c/input_latency_b3.csv) logs samples `17..27` (`n = 11`, following an earlier embedded `# SUMMARY samples=20 ...` line).

### Supply Voltage Stability & Droop Check
- **`droop_trace.csv` (`473.60 s`, `B3` at `20 Hz`):** $V_{\text{bus}}$ ranged from **`4557.0 mV` (`4.557 V`)** (at `t = 404.4 s`) to **`4693.0 mV` (`4.693 V`)** (mean `4627.7 mV`), with zero brownout resets. Across the `4` dormant-wake steps captured in `droop_trace.csv`, the instantaneous battery ESR step was **`68–80 mV`** (`~1.0 mA -> 24–25 mA`).
- **Across All 12 Experiment B Runs:** The lowest post-`t0` $V_{\text{bus}}$ recorded anywhere was **`4217.0 mV` (`4.217 V`)** in `b3_cycle_run3.csv` — leaving a **`>2.42 V` margin** above the RP2040 `1.80 V` minimum operating voltage.
- **Bandwidth Caveat:** The `20 Hz` (`12-bit × 8`) `INA219` logger resolves steady-state and `50 ms`-averaged battery sag cleanly, but cannot resolve sub-millisecond `VSYS`/`3V3` switching transients (an oscilloscope probe would be required for microsecond peak-droop claims).

![Experiment C Latencies & Droop Trace](figures/exp_c_latency_and_droop.png)

---

## 8. Limitations & Remaining Report / Submission Notes

1. **Sleep-Floor Quantization:** In `B3 Sleep`, whole-system current sits at **`1.00 mA`** — exactly `1 LSB` on the `0.010 Ω` `SEN0291` shunt. True dormant draw of the RP2040 + RT6150B + SSD1306 + joystick divider could therefore lie within `~0.5–1.5 mA` (with the `1-LSB` negative offset observed in `Off` suggesting actual `B3 Sleep` may even be slightly lower than `1.00 mA` if calibrated against a microammeter/DMM).
2. **Single-Build Latency Scope:** Experiment C (`wake_latency_b3.csv`, `input_latency_b3.csv`) was captured on `B3` (the full low-power configuration); `B0`–`B2` latencies were not separately logged with `latency_probe.ino`, though `B3` represents the worst-case wake path (dormant ROSC/clock restore + `0xAF` OLED re-enable).
3. **Minor Remaining Documentation Blanks:** In [`ina219_diag_notes.txt`](data/rig_calibration/ina219_diag_notes.txt#L50-L53), the optional series DMM check, unloaded `3×AA` open-circuit voltage, and exact detected OLED I²C address (`0x3C` vs. `0x3D`) remain blank.

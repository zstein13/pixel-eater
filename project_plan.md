# ENPM 818L Project Plan: Low-Power Handheld Game Console (`Pixel Eater`)

**Author:** Zachary Steinberg  
**Target Completion Date:** December 2, 2026  
**Course:** ENPM 818L — Special Topics in Engineering: Low Power Design  
**Target Device:** Raspberry Pi Pico (RP2040 MCU)  
**Measurement Rig:** Seeeduino V4.3 + DFRobot Gravity I2C Digital Wattmeter (INA219)  

---

## 1. System Overview & Constraints

### 1.1 Scope Boundary
* **Included:** Refactoring `Pixel Eater` firmware, implementing centralized state management (`power_mgr`), adding hardware sleep and display power-gating, building `B0`–`B3` build variants, logging whole-system power via an external wattmeter rig, performing Experiments A–C, and generating analysis/report deliverables.
* **Excluded:** Custom PCB fabrication, battery charging circuitry, RTOS integration, new game features, additional sensors, or wireless networking.

### 1.2 Hardware Topology & Power Routing
```
 [ 3xAA Battery Box (~4.5V) ]
            │
    [ SPST Mechanical Switch ]
            │
            ├────► [ Wattmeter IN+ ]
            │      [ Wattmeter IN- ] ────► [ Pico VSYS (Pin 39) ]
            │                                    │
            │                                    ├────► 3V3(OUT) (Pin 36) ──► OLED VCC & Joystick VCC
            │                                    └────► GND (Pin 38/23)  ──► Shared Common Ground
            │
  [ Seeeduino V4.3 ] ──(I2C Grove)──► [ Wattmeter I2C Port ] (Powered independently via USB)
```

---

## 2. Phase-by-Phase Roadmap (Nov 21 – Dec 2, 2026)

```
Nov 21-22     Nov 22-23     Nov 23-24     Nov 24-26     Nov 27-29     Nov 30        Dec 1-2
  Phase 1 ───►  Phase 2 ───►  Phase 3 ───►  Phase 4 ───►  Phase 5 ───►  Phase 6 ───► Phase 7
 Setup &      Wattmeter      Sleep &      Firmware &      Exp A, B, C    Data &       Report &
 Wiring       Rig Test       Display      B0-B3 Builds    Data Runs     Analysis      Submission
```

### Phase 1: Environment Setup & Hardware Baseline (Nov 21–22)
* [ ] **Git Archiving:** Create Git release tag `v0-original` on untouched code; archive baseline `.zip`.
* [ ] **Hardware Inspection:** Confirm GP4/GP5 (I2C0), GP15 (Button), GP26/27 (Joystick ADC), and physical off switch on 3xAA holder.
* [ ] **Safety Verification:** Ensure battery power is disconnected or switched OFF whenever Pico is connected to USB.

### Phase 2: Wattmeter Measurement Rig Setup (Nov 22–23)
* [ ] **Inline Wiring:** Wire switched battery `+` to Wattmeter `IN+`, Wattmeter `IN-` to Pico `VSYS`, shared `GND`.
* [ ] **Seeeduino Logger Sketch:** Flash Arduino sketch to sample bus voltage ($V_{\text{bus}}$) and current ($I_{\text{bus}}$) at 10 Hz–20 Hz over I2C (`SEN0291` / INA219).
* [ ] **Rig Validation:** Verify raw CSV output over Serial (`timestamp_ms, bus_voltage_mV, current_mA, power_mW`). Confirm zero-current reading in physical `OFF` mode.

### Phase 3: Isolated Low-Power Hardware Proofs (Nov 23–24)
* [ ] **OLED Power Control:** Verify `0xAE` (Display OFF) drops current and `0xAF` (Display ON) restores frame buffer cleanly without I2C hangs.
* [ ] **Pico Dormant Sleep:** Implement minimal test application for RP2040 dormant mode with `GP15` active-low wake interrupt.
* [ ] **Wake Recovery:** Measure raw MCU sleep current and verify clean boot-free resume.

### Phase 4: Modular Firmware Architecture & Build Matrix (Nov 24–26)
* [ ] **Build Infrastructure:** Restructure repository with CMake build flags (`-DPOWER_BUILD=0|1|2|3`).
* [ ] **Module Refactoring:**
  * `input.c/.h`: Button ISR, 20 ms debounce, joystick center auto-calibration & noise deadband.
  * `game.c/.h`: Encapsulated `game_state_t` (score, positions, deterministic RNG state).
  * `display.c/.h`: Pointer-based SSD1306 API, dirty-flag frame drawing at $\ge 20\text{ Hz}$.
  * `power_mgr.c/.h`: Centralized FSM (`ACTIVE`, `IDLE`, `SLEEP`), telemetry RAM log, input-replay engine.
* [ ] **Build Validation:** Compile and verify all four variants:
  * `B0` (Reference baseline)
  * `B1` (Display gating only)
  * `B2` (CPU sleep gating only)
  * `B3` (Combined display + CPU sleep optimization)

### Phase 5: Experimental Execution & Logging (Nov 27–29)
* [ ] **Steady-State Runs:** Execute 3x 30-second steady-state power logs per available state across `B0`–`B3`.
* [ ] **Experiment A (State Transition & Recovery):** Complete 30 consecutive sleep/wake cycles and 10 physical off/on cycles.
* [ ] **Experiment B (10-Minute Energy Cycle):** Perform 3 independent 10-minute logged runs for each build (`B0`–`B3`), totaling 12 runs (~2.5 hours logging).
* [ ] **Experiment C (Latency & Signal Integrity):** Measure button wake latency ($\le 500\text{ ms}$) and input latency ($\le 100\text{ ms}$) across $\ge 10$ samples using GPIO marker pin. Check for bus voltage droop.
* [ ] **Target Verification:** Check if `B3` hits $\ge 50\%$ Sleep power reduction and $\ge 30\%$ 10-min cycle energy reduction vs `B0`. (If missed, implement and log one corrective test).

### Phase 6: Data Processing & Quantitative Analysis (Nov 30)
* [ ] **Python Analytics Engine:** Write script to parse CSV files, compute numerical integrals, mean power, std dev, and continuous/cycle battery life.
* [ ] **Break-Even Analysis:** Calculate break-even sleep duration ($T_{\text{BE}}$).
* [ ] **Figure Generation:** Plot 10-minute power vs. time traces for `B0`–`B3` overlay, state transition latency markers, and steady-state bar charts.

### Phase 7: Report Writing, Demo & Final Delivery (Dec 1–2)
* [ ] **Documentation:** Write 6–8 page final report covering system design, methodology, trade-offs, and empirical results.
* [ ] **Demo Preparation:** Record backup demo video showing battery-only gameplay, 10 s Idle transition, 60 s Sleep transition, clean wake, and physical off.
* [ ] **Repository Cleanup:** Ensure `GEMINI.md`, `README.md`, CMake scripts, raw CSVs, and Python scripts are tagged and pushed.

---

## 3. Detailed Experimental Methodologies

### 3.1 Steady-State Characterization Protocol
* **Objective:** Establish baseline power consumption for each valid state (`Active`, `Idle`, `Sleep`) across variants `B0`–`B3`.
* **Procedure:**
  1. Boot system on battery power into target state.
  2. Hold screen scene constant (fixed avatar position, 10 static dots, fixed brightness).
  3. Record wattmeter CSV data for **30 seconds** at 10 Hz (300 data points per run).
  4. Repeat **3 independent times** per state per build variant.
  5. Report mean current ($\text{mA}$), mean voltage ($\text{V}$), mean power ($\text{mW}$), and range ($\pm\text{mW}$).

### 3.2 Experiment A: State Transition & Recovery Verification
* **Objective:** Prove system stability across transitions, absence of memory leaks/hangs, and correct wake behavior.
* **Test Protocol:**
  * **30 Consecutive Sleep/Wake Cycles:**
    1. Allow system to enter `SLEEP` at 60 s inactivity.
    2. Press `GP15` button to trigger wake.
    3. Verify resume in $\le 500\text{ ms}$, game state preserved, score intact, display restored.
    4. Log pass/fail and any anomaly for 30 consecutive cycles.
  * **10 Physical Off/On Cycles:**
    1. Flip mechanical power switch to OFF during active gameplay.
    2. Wait 3 seconds, flip switch back to ON.
    3. Verify clean system reboot, initial start menu load, and zero bus lockups over 10 trials.
  * **Edge Case Validation:**
    * *Held Button at Sleep Entry:* Hold `GP15` past 60 s mark; verify MCU does not rapidly loop wake/sleep.
    * *Wake Press Consumption:* Verify the button press that wakes the device from `SLEEP` does **not** trigger an unintended gameplay menu selection or pause toggle.
    * *Joystick Noise Immunity:* Wiggle joystick within centered deadband during `IDLE` state; verify system remains in `IDLE` without false wakes.

### 3.3 Experiment B: 10-Minute Repeatable Cycle Protocol
* **Objective:** Compare whole-device energy consumption over a standardized 10-minute ($600\text{ s}$) operational profile across `B0`, `B1`, `B2`, and `B3`.
* **10-Minute Timeline:**
  $$\text{Timeline: } \underbrace{0\text{ s} \longrightarrow 120\text{ s}}_{\text{Active Replay}} \longrightarrow \underbrace{120\text{ s} \longrightarrow 480\text{ s}}_{\text{Inactive (Idle/Sleep)}} \longrightarrow \underbrace{480\text{ s} \longrightarrow 600\text{ s}}_{\text{Wake + Active Replay}}$$

  * **$t = 0\text{ s} \to 120\text{ s}$ (Active Phase - 2 mins):** Deterministic input replay script sends valid motion commands at regular intervals ($< 10\text{ s}$ spacing).
  * **$t = 120\text{ s}$ (Final Input):** Replay engine halts; joystick centered, button released.
  * **$t = 130\text{ s}$ (Idle Threshold):** Inactivity reaches $10\text{ s}$. `B1`, `B2`, `B3` enter `IDLE` (OLED OFF on `B1`/`B3`, CPU light sleep on `B2`/`B3`). `B0` stays active.
  * **$t = 180\text{ s}$ (Sleep Threshold):** Total inactivity reaches $60\text{ s}$ (counted from $t = 120\text{ s}$). `B2` and `B3` enter deep `SLEEP`.
  * **$t = 480\text{ s}$ (Wake Trigger):** `GP15` button press issued to wake MCU.
  * **$t = 480\text{ s} \to 600\text{ s}$ (Active Phase - 2 mins):** Replay engine resumes active gameplay.
* **Run Count:** **3 complete 10-minute runs** for each build variant ($4 \times 3 = 12$ runs total).

### 3.4 Experiment C: Latency, Timing & Voltage Stability Protocol
* **Objective:** Quantify user-perceived responsiveness, state change delays, and supply voltage stability.
* **Test Protocol:**
  * **Wake Latency ($\le 500\text{ ms}$ Target):** Assert high signal on dedicated Pico GPIO marker pin at button interrupt entry; pull low when OLED first pixel update completes over I2C. Time pulse width using external logic analyzer / secondary MCU counter ($\ge 10$ samples).
  * **Input Response Latency ($\le 100\text{ ms}$ Target):** Measure time from joystick ADC threshold breach to OLED I2C buffer transmission completion ($\ge 10$ samples).
  * **Voltage Droop Check:** Analyze wattmeter $V_{\text{bus}}$ log during wake transition and display illuminate events. Confirm $V_{\text{bus}}$ stays within Pico operating limits ($\ge 1.8\text{ V}$) without brownout resets.

---

## 4. Mathematical Framework & Data Analysis

### 4.1 Energy Integration
Total energy $E_{\text{cycle}}$ (in Joules) consumed during a test duration $T$ is computed via trapezoidal numerical integration of instantaneous power:

$$E_{\text{cycle}} = \int_{0}^{T} V(t) \cdot I(t) \, dt \approx \sum_{i=1}^{N-1} \left( \frac{V_i \cdot I_i + V_{i+1} \cdot I_{i+1}}{2} \right) \Delta t_i$$

Where:
* $V_i$ is bus voltage at sample $i$ (in Volts).
* $I_i$ is bus current at sample $i$ (in Amperes).
* $\Delta t_i = t_{i+1} - t_i$ is the sampling interval (in seconds).

### 4.2 Average Power & Relative Savings
Average cycle power $P_{\text{avg}}$ (in Watts or mW):

$$P_{\text{avg}} = \frac{E_{\text{cycle}}}{T}$$

Percentage reduction in cycle energy for build variant $B_k$ relative to baseline $B_0$:

$$\text{Energy Savings (\%)} = \left( 1 - \frac{E_{\text{cycle}, B_k}}{E_{\text{cycle}, B_0}} \right) \times 100\%$$

### 4.3 Battery Life Estimation
For a 3xAA battery pack with nominal capacity $C_{\text{mAh}} = 2500\text{ mAh}$ at nominal voltage $V_{\text{nom}} = 4.5\text{ V}$ (Total Energy $E_{\text{batt}} = C_{\text{mAh}} \times V_{\text{nom}} \times 3.6\text{ J/mWh} \approx 40,500\text{ J}$):

1. **Continuous Active Battery Life ($T_{\text{active}}$):**
   $$T_{\text{active}} = \frac{C_{\text{mAh}}}{I_{\text{avg, active}}} \times \eta_{\text{derate}}$$

2. **10-Minute Operational Cycle Battery Life ($T_{\text{cycle}}$):**
   $$T_{\text{cycle}} = \frac{E_{\text{batt}} \times \eta_{\text{derate}}}{P_{\text{avg, cycle}}}$$

*(Note: Use derating factor $\eta_{\text{derate}} = 0.85$ to account for regulator inefficiency and battery discharge curves).*

### 4.4 Break-Even Sleep Duration ($T_{\text{BE}}$)
Entering and exiting `SLEEP` incurs an energy overhead $E_{\text{overhead}}$ due to clock reconfiguration, pin setup, display re-initialization, and context preservation.

$$E_{\text{overhead}} = E_{\text{transition, in}} + E_{\text{transition, out}}$$

Break-even sleep time $T_{\text{BE}}$ is the minimum duration the system must remain in `SLEEP` for the energy saved to exceed the transition overhead:

$$T_{\text{BE}} = \frac{E_{\text{overhead}}}{P_{\text{active}} - P_{\text{sleep}}}$$

If $E_{\text{overhead}}$ is below instrument resolution ($\le 1\text{ mA} \cdot \text{sample}$), state an uncertainty-bounded limit based on sample rate:

$$T_{\text{BE}} \le \Delta t_{\text{sample}} \quad (\text{e.g., } \le 50\text{ ms})$$

---

## 5. Summary Metrics & Deliverables Checklist

### 5.1 Required Experimental Summary Table Format (For Report)

| Metric | Build `B0` (Ref) | Build `B1` (Display) | Build `B2` (CPU) | Build `B3` (Combined) | Target / Requirement |
|---|---|---|---|---|---|
| **Active Power ($P_{\text{active}}$)** | -- mW | -- mW | -- mW | -- mW | Baseline reference |
| **Idle Power ($P_{\text{idle}}$)** | -- mW | -- mW | -- mW | -- mW | Document savings |
| **Sleep Power ($P_{\text{sleep}}$)** | -- mW | -- mW | -- mW | -- mW | **$\ge 50\%$ drop vs $B_0$** |
| **10-Min Cycle Energy ($E_{\text{cycle}}$)** | -- J | -- J | -- J | -- J | **$\ge 30\%$ drop vs $B_0$** |
| **Wake Latency ($t_{\text{wake}}$)** | N/A | N/A | -- ms | -- ms | **$\le 500\text{ ms}$** |
| **Input Latency ($t_{\text{input}}$)** | -- ms | -- ms | -- ms | -- ms | **$\le 100\text{ ms}$** |
| **Est. Cycle Battery Life** | -- hrs | -- hrs | -- hrs | -- hrs | Quantitative model |

### 5.2 Final Submission Check-Off
* [ ] **Source Code & Git Tag:** Clean, modular C codebase tagged as `v1.0-final` with build flags for `B0`–`B3`.
* [ ] **Raw Data Directory:** `data/` folder containing all 12 raw CSV trace files from Experiment B + steady-state logs.
* [ ] **Python Analysis Scripts:** Executable script generating all numeric summaries and report plots.
* [ ] **Written Report:** 6–8 page PDF covering abstract, hardware design, low-power state machine, experimental methodology, analysis plots, and conclusion.
* [ ] **Live/Recorded Demo:** Demonstration of standalone battery operation, state transitions, clean wake, and zero menu misfires.
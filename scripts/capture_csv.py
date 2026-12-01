#!/usr/bin/env python3
"""
Zero-dependency serial CSV capture utility for Pixel Eater power experiments.

Reads 20 Hz CSV lines from the Seeeduino V4.3 + SEN0291 (wattmeter_logger.ino)
over macOS POSIX serial (termios/select) and writes cleanly formatted CSV files
with recommended names for Steady-State (Step 2), Experiment B (Step 4), or
custom single captures.
"""

import argparse
import glob
import os
import select
import statistics
import sys
import termios
import time
from pathlib import Path
from typing import Optional, Tuple

DEFAULT_HEADER = "timestamp_ms,bus_voltage_mV,current_mA,power_mW"
DEFAULT_BAUD = 115200
POWER_ON_THRESHOLD_MV = 1500.0

VALID_STATES_BY_BUILD = {
    "off": ["off"],
    "b0": ["active", "idle"],
    "b1": ["active", "idle"],
    "b2": ["active", "idle", "sleep"],
    "b3": ["active", "idle", "sleep"],
}


def find_serial_port(explicit_port: Optional[str]) -> str:
    """Resolve the serial device path, auto-detecting macOS Seeeduino USB ports."""
    if explicit_port:
        return explicit_port

    candidates = sorted(
        glob.glob("/dev/cu.usbserial-*") + glob.glob("/dev/cu.usbmodem*")
    )
    if not candidates:
        raise FileNotFoundError(
            "No /dev/cu.usbserial-* or /dev/cu.usbmodem* device found. "
            "Plug in the Seeeduino V4.3 or pass --port <device>."
        )
    if len(candidates) > 1:
        print(
            f"Multiple serial ports detected ({', '.join(candidates)}); "
            f"using {candidates[0]}. Pass --port to choose another."
        )
    return candidates[0]


def open_serial(port: str, baud: int) -> int:
    """Open a POSIX serial device in non-blocking 8N1 raw mode."""
    if baud != 115200:
        raise ValueError(f"Unsupported baud rate {baud}; expected 115200.")

    fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    try:
        attrs = termios.tcgetattr(fd)
        # Raw input/output/local modes via TCSANOW (avoids TCSAFLUSH blocking
        # when the device is already actively streaming before open).
        attrs[0] &= ~(
            termios.IGNBRK
            | termios.BRKINT
            | termios.PARMRK
            | termios.ISTRIP
            | termios.INLCR
            | termios.IGNCR
            | termios.ICRNL
            | termios.IXON
            | termios.IXOFF
            | termios.IXANY
        )
        attrs[1] &= ~termios.OPOST
        attrs[2] = (
            attrs[2] & ~(termios.PARENB | termios.CSTOPB | termios.CSIZE)
        ) | termios.CS8 | termios.CREAD | termios.CLOCAL
        if hasattr(termios, "CRTSCTS"):
            attrs[2] &= ~termios.CRTSCTS
        attrs[3] &= ~(
            termios.ECHO
            | termios.ECHONL
            | termios.ICANON
            | termios.ISIG
            | termios.IEXTEN
        )
        attrs[4] = termios.B115200  # ispeed
        attrs[5] = termios.B115200  # ospeed
        attrs[6][termios.VMIN] = 0
        attrs[6][termios.VTIME] = 0
        termios.tcsetattr(fd, termios.TCSANOW, attrs)
    except Exception:
        os.close(fd)
        raise
    return fd


class SerialLineReader:
    """Buffered non-blocking line reader over a POSIX file descriptor."""

    def __init__(self, fd: int) -> None:
        self.fd = fd
        self._buf = bytearray()

    def drain(self) -> None:
        """Discard any pending unread bytes and partial line fragments."""
        while True:
            rlist, _, _ = select.select([self.fd], [], [], 0.0)
            if not rlist:
                break
            try:
                chunk = os.read(self.fd, 4096)
            except BlockingIOError:
                break
            if not chunk:
                break
        self._buf.clear()
        # Drop the next partial fragment up to the first newline so the caller
        # always starts cleanly on a complete line boundary.
        deadline = time.monotonic() + 0.5
        while time.monotonic() < deadline:
            remaining = max(0.0, deadline - time.monotonic())
            rlist, _, _ = select.select([self.fd], [], [], min(0.05, remaining))
            if not rlist:
                continue
            try:
                chunk = os.read(self.fd, 4096)
            except BlockingIOError:
                continue
            if not chunk:
                continue
            nl = chunk.find(b"\n")
            if nl != -1:
                self._buf.extend(chunk[nl + 1 :])
                return

    def read_line(self, timeout: float = 0.5) -> Optional[str]:
        """Read one newline-terminated UTF-8 line, or return None on timeout."""
        deadline = time.monotonic() + timeout
        while True:
            nl = self._buf.find(b"\n")
            if nl != -1:
                raw = bytes(self._buf[:nl])
                del self._buf[: nl + 1]
                return raw.decode("utf-8", errors="replace").strip()

            remaining = deadline - time.monotonic()
            if remaining <= 0:
                return None

            rlist, _, _ = select.select([self.fd], [], [], min(0.1, remaining))
            if not rlist:
                continue
            try:
                chunk = os.read(self.fd, 4096)
            except BlockingIOError:
                continue
            if chunk:
                self._buf.extend(chunk)

    def wait_for_stream(self, timeout: float = 6.0) -> None:
        """Wait for initial Arduino reset/banner and verify lines arrive."""
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            line = self.read_line(timeout=0.5)
            if line and parse_wattmeter_row(line) is not None:
                return
        raise TimeoutError(
            "Timed out waiting for valid CSV rows from the Seeeduino. "
            "Check that wattmeter_logger.ino is flashed at 115200 baud."
        )


def parse_wattmeter_row(
    line: str,
) -> Optional[Tuple[float, float, float, float]]:
    """Parse 'timestamp_ms,bus_voltage_mV,current_mA,power_mW' or return None."""
    if not line or line.startswith("#") or line.startswith("timestamp_ms"):
        return None
    parts = line.split(",")
    if len(parts) != 4:
        return None
    try:
        return (
            float(parts[0]),
            float(parts[1]),
            float(parts[2]),
            float(parts[3]),
        )
    except ValueError:
        return None


def confirm_overwrite(path: Path, overwrite: bool) -> bool:
    """Return True if path can be written, prompting if it already exists."""
    if not path.exists() or overwrite:
        return True
    ans = input(f"  {path} already exists. Overwrite? [y/N]: ").strip().lower()
    return ans in ("y", "yes")


def wait_for_power_on(
    reader: SerialLineReader, threshold_mv: float = POWER_ON_THRESHOLD_MV
) -> Tuple[str, Tuple[float, float, float, float]]:
    """Block until bus_voltage_mV >= threshold_mv, printing live standby status."""
    print(
        f"  Waiting for battery switch ON (Vbus >= {threshold_mv:.0f} mV)..."
    )
    last_status = 0.0
    while True:
        line = reader.read_line(timeout=0.5)
        if not line:
            continue
        parsed = parse_wattmeter_row(line)
        if parsed is None:
            continue
        _, v_mv, i_ma, _ = parsed
        if v_mv >= threshold_mv:
            print(f"  Power ON detected (Vbus={v_mv:.1f} mV). Starting timer.")
            return line, parsed
        now = time.monotonic()
        if now - last_status >= 1.0:
            last_status = now
            print(
                f"    standby: Vbus={v_mv:.1f} mV, I={i_ma:.2f} mA",
                end="\r",
                flush=True,
            )


def run_timed_capture(
    reader: SerialLineReader,
    out_path: Path,
    duration_s: float,
    header: Optional[str],
    keep_comments: bool,
    raw_mode: bool,
    wait_on: bool,
    wake_cue_s: Optional[float] = None,
) -> int:
    """Capture serial data to out_path for duration_s seconds and print summary."""
    out_path.parent.mkdir(parents=True, exist_ok=True)
    reader.drain()

    first_row: Optional[Tuple[str, Tuple[float, float, float, float]]] = None
    if wait_on:
        first_row = wait_for_power_on(reader)

    voltages = []
    currents = []
    powers = []
    rows_written = 0
    wake_cued = False

    start = time.monotonic()
    last_progress = 0.0

    with out_path.open("w", encoding="utf-8", newline="\n") as f:
        if header and not raw_mode:
            f.write(header + "\n")

        if first_row is not None:
            line, parsed = first_row
            f.write(line + "\n")
            rows_written += 1
            voltages.append(parsed[1])
            currents.append(parsed[2])
            powers.append(parsed[3])

        try:
            while True:
                elapsed = time.monotonic() - start
                if duration_s > 0 and elapsed >= duration_s:
                    break

                if wake_cue_s is not None and not wake_cued and elapsed >= wake_cue_s:
                    wake_cued = True
                    print(
                        f"\n  >>> {wake_cue_s:.0f} s REACHED: PRESS GP15 TO WAKE NOW <<<\a"
                    )

                line = reader.read_line(timeout=0.2)
                if not line:
                    continue

                if raw_mode:
                    f.write(line + "\n")
                    rows_written += 1
                    continue

                if line.startswith("#"):
                    if keep_comments:
                        f.write(line + "\n")
                    continue

                parsed = parse_wattmeter_row(line)
                if parsed is None:
                    continue

                f.write(line + "\n")
                rows_written += 1
                _, v_mv, i_ma, p_mw = parsed
                voltages.append(v_mv)
                currents.append(i_ma)
                powers.append(p_mw)

                now = time.monotonic()
                if now - last_progress >= 1.0:
                    last_progress = now
                    target_str = f"/{duration_s:.0f}s" if duration_s > 0 else "s"
                    print(
                        f"    [{elapsed:5.1f}{target_str}] "
                        f"V={v_mv:6.1f} mV  I={i_ma:6.2f} mA  P={p_mw:6.2f} mW",
                        end="\r",
                        flush=True,
                    )
        except KeyboardInterrupt:
            print("\n  Capture stopped early by user.")

    print(" " * 78, end="\r")
    print(f"  Saved {rows_written} rows -> {out_path}")
    if voltages:
        print(
            f"  Summary: Vbus={statistics.mean(voltages):.1f} mV | "
            f"I={statistics.mean(currents):.2f} mA "
            f"[{min(currents):.2f}..{max(currents):.2f}] | "
            f"P={statistics.mean(powers):.2f} mW "
            f"[{min(powers):.2f}..{max(powers):.2f}]"
        )
    return rows_written


def steady_filename(build: str, state: str, run_idx: int) -> str:
    """Return the recommended steady-state CSV filename from testing_guide.md."""
    if build == "off":
        return f"off_run{run_idx}.csv"
    return f"{build}_{state}_run{run_idx}.csv"


def cmd_steady(args: argparse.Namespace, reader: SerialLineReader) -> int:
    """Run Step 2 steady-state captures sequentially with recommended filenames."""
    states = [args.state] if args.state else VALID_STATES_BY_BUILD[args.build]
    for state in states:
        if state not in VALID_STATES_BY_BUILD[args.build]:
            raise ValueError(
                f"State '{state}' is not valid for build '{args.build}'. "
                f"Valid: {VALID_STATES_BY_BUILD[args.build]}"
            )

    run_indices = [args.run] if args.run else list(range(1, args.runs + 1))
    out_dir = Path(args.out_dir)

    for state in states:
        for idx in run_indices:
            fname = steady_filename(args.build, state, idx)
            out_path = out_dir / fname
            print(f"\n=== Steady-State: {fname} ({args.duration:.0f} s) ===")
            if not confirm_overwrite(out_path, args.overwrite):
                print("  Skipped.")
                continue
            if not args.no_prompt:
                prompt_state = (
                    "SPST switch OFF (Pico USB unplugged)"
                    if args.build == "off"
                    else f"{args.build.upper()} in {state.upper()}"
                )
                input(f"  Put hardware into {prompt_state}, then press Enter to record...")

            run_timed_capture(
                reader=reader,
                out_path=out_path,
                duration_s=args.duration,
                header=DEFAULT_HEADER,
                keep_comments=False,
                raw_mode=False,
                wait_on=False,
            )
    return 0


def cmd_exp_b(args: argparse.Namespace, reader: SerialLineReader) -> int:
    """Run Step 4 Experiment B 600 s captures with recommended filenames."""
    run_indices = [args.run] if args.run else list(range(1, args.runs + 1))
    out_dir = Path(args.out_dir)

    for idx in run_indices:
        fname = f"{args.build}_cycle_run{idx}.csv"
        out_path = out_dir / fname
        print(f"\n=== Experiment B: {fname} ({args.duration:.0f} s) ===")
        if not confirm_overwrite(out_path, args.overwrite):
            print("  Skipped.")
            continue
        if not args.no_prompt:
            if args.wait_power_on:
                input(
                    "  Ensure Pico USB is unplugged, joystick centered, and SPST switch OFF.\n"
                    "  Press Enter to arm logger (capture starts when you flip switch ON)..."
                )
            else:
                input(
                    "  Flip SPST switch ON and press Enter immediately to start 600 s capture..."
                )

        run_timed_capture(
            reader=reader,
            out_path=out_path,
            duration_s=args.duration,
            header=DEFAULT_HEADER,
            keep_comments=True,
            raw_mode=False,
            wait_on=args.wait_power_on,
            wake_cue_s=args.wake_cue,
        )
    return 0


def cmd_single(args: argparse.Namespace, reader: SerialLineReader) -> int:
    """Capture a single timed or Ctrl+C-terminated serial log to an arbitrary path."""
    out_path = Path(args.out)
    print(f"\n=== Single Capture: {out_path} ===")
    if not confirm_overwrite(out_path, args.overwrite):
        print("  Skipped.")
        return 0
    if not args.no_prompt:
        input("  Press Enter to begin capture...")

    run_timed_capture(
        reader=reader,
        out_path=out_path,
        duration_s=args.duration,
        header=None if args.raw else args.header,
        keep_comments=args.keep_comments,
        raw_mode=args.raw,
        wait_on=args.wait_power_on,
    )
    return 0


def build_parser() -> argparse.ArgumentParser:
    """Construct the CLI argument parser."""
    parser = argparse.ArgumentParser(
        description="Capture Seeeduino V4.3 + SEN0291 serial CSV logs to data/."
    )
    parser.add_argument(
        "--port",
        default=None,
        help="Serial device path (auto-detects /dev/cu.usbserial-* or /dev/cu.usbmodem*)",
    )
    parser.add_argument(
        "--baud",
        type=int,
        default=DEFAULT_BAUD,
        help="Serial baud rate (default: 115200)",
    )
    parser.add_argument(
        "--overwrite",
        action="store_true",
        help="Overwrite existing CSV files without prompting",
    )
    parser.add_argument(
        "--no-prompt",
        action="store_true",
        help="Start each capture immediately without waiting for Enter",
    )

    sub = parser.add_subparsers(dest="command", required=True)

    p_steady = sub.add_parser(
        "steady",
        help="Step 2 Steady-State runs (3 x 30 s per state -> data/steady_state/)",
    )
    p_steady.add_argument(
        "--build",
        required=True,
        choices=sorted(VALID_STATES_BY_BUILD.keys()),
        help="Target build (off, b0, b1, b2, b3)",
    )
    p_steady.add_argument(
        "--state",
        default=None,
        choices=["off", "active", "idle", "sleep"],
        help="Capture only one state (default: all valid states for --build)",
    )
    p_steady.add_argument(
        "--runs",
        type=int,
        default=3,
        help="Number of runs per state (default: 3)",
    )
    p_steady.add_argument(
        "--run",
        type=int,
        default=None,
        help="Capture only a specific run index (e.g. --run 2)",
    )
    p_steady.add_argument(
        "--duration",
        type=float,
        default=30.0,
        help="Seconds to log per run (default: 30)",
    )
    p_steady.add_argument(
        "--out-dir",
        default="data/steady_state",
        help="Output directory (default: data/steady_state)",
    )

    p_expb = sub.add_parser(
        "exp-b",
        help="Experiment B 10-minute usage cycle runs (-> data/exp_b/)",
    )
    p_expb.add_argument(
        "--build",
        required=True,
        choices=["b0", "b1", "b2", "b3"],
        help="Target build (b0, b1, b2, b3)",
    )
    p_expb.add_argument(
        "--runs",
        type=int,
        default=3,
        help="Number of 600 s cycles to capture (default: 3)",
    )
    p_expb.add_argument(
        "--run",
        type=int,
        default=None,
        help="Capture only a specific run index (e.g. --run 1)",
    )
    p_expb.add_argument(
        "--duration",
        type=float,
        default=602.0,
        help="Seconds to log after t0 (default: 602 so 600 s event is captured)",
    )
    p_expb.add_argument(
        "--wake-cue",
        type=float,
        default=480.0,
        help="Print/bell GP15 wake reminder at N seconds (default: 480)",
    )
    p_expb.add_argument(
        "--wait-power-on",
        dest="wait_power_on",
        action="store_true",
        default=True,
        help="Wait for Vbus >= 1500 mV to start timer automatically (default)",
    )
    p_expb.add_argument(
        "--no-wait-power-on",
        dest="wait_power_on",
        action="store_false",
        help="Start 600 s timer immediately without waiting for Vbus threshold",
    )
    p_expb.add_argument(
        "--out-dir",
        default="data/exp_b",
        help="Output directory (default: data/exp_b)",
    )

    p_single = sub.add_parser(
        "single",
        help="Capture a single custom file (e.g. Experiment C droop or latency)",
    )
    p_single.add_argument("--out", required=True, help="Output CSV path")
    p_single.add_argument(
        "--duration",
        type=float,
        default=30.0,
        help="Seconds to capture (0 = until Ctrl+C, default: 30)",
    )
    p_single.add_argument(
        "--header",
        default=DEFAULT_HEADER,
        help=f"CSV header line (default: {DEFAULT_HEADER})",
    )
    p_single.add_argument(
        "--keep-comments",
        action="store_true",
        help="Preserve '#' comment lines in output CSV",
    )
    p_single.add_argument(
        "--raw",
        action="store_true",
        help="Write all non-empty serial lines verbatim (useful for latency_probe.ino)",
    )
    p_single.add_argument(
        "--wait-power-on",
        action="store_true",
        help="Wait for Vbus >= 1500 mV before starting capture",
    )

    return parser


def main() -> int:
    parser = build_parser()
    args = parser.parse_args()

    port = find_serial_port(args.port)
    print(f"Opening {port} at {args.baud} baud...")
    fd = open_serial(port, args.baud)
    try:
        reader = SerialLineReader(fd)
        if args.command == "single" and args.raw:
            time.sleep(0.2)
        else:
            reader.wait_for_stream()

        if args.command == "steady":
            return cmd_steady(args, reader)
        if args.command == "exp-b":
            return cmd_exp_b(args, reader)
        return cmd_single(args, reader)
    finally:
        os.close(fd)


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""Experiment 009 host side: record the ESP32-S31 SPP probe's serial log.

Reads the board's serial port until the firmware prints a DONE line (or
--timeout), prefixing every line with a UTC timestamp. Read-only towards the
printer: this tool only talks to the ESP32 over USB.

Outputs (never overwritten; names carry a UTC timestamp):
  <out-dir>/esp32-probe-<UTC>.log   every serial line, UTC-prefixed, addresses masked
  <out-dir>/esp32-probe-<UTC>.bin   concatenated RX payload bytes from the printer
  <out-dir>/esp32-probe-<UTC>.json  events, SHA-256 of .log/.bin, PPVP frame summary
Exit codes: 0 RX bytes seen, 3 finished without RX bytes, 4 timeout before DONE.
"""
import argparse
import glob
import hashlib
import json
import re
import sys
import time
from datetime import datetime, timezone
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from spp_listen import summarize  # noqa: E402

MAC_RE = re.compile(r"\b([0-9A-Fa-f]{2}[:-]){5}[0-9A-Fa-f]{2}\b")


def utc_now() -> str:
    return datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%S.%fZ")


def mask_macs(line: str) -> str:
    """Keep only the last two octets of any full Bluetooth address in a log line."""
    return MAC_RE.sub(lambda m: "xx:xx:xx:xx:" + m.group(0)[-5:].replace("-", ":"), line)


def parse_line(line: str):
    """Parse 'P210R,<ms>,<KIND>,<rest>' into (ms, kind, rest); None for other lines."""
    if not line.startswith("P210R,"):
        return None
    parts = line.rstrip("\r\n").split(",", 3)
    if len(parts) < 3 or not parts[1].lstrip("-").isdigit():
        return None
    return int(parts[1]), parts[2], parts[3] if len(parts) > 3 else ""


def rx_bytes(rest: str) -> bytes:
    """RX/TX rest is '<len>,<hex>'; validate the length so truncated lines are caught."""
    length, _, hexdata = rest.partition(",")
    data = bytes.fromhex(hexdata.strip())
    if len(data) != int(length):
        raise ValueError(f"RX length mismatch: header {length}, got {len(data)} bytes")
    return data


def collect(lines) -> dict:
    """Fold parsed firmware lines into events, RX bytes and the final result."""
    out = {"events": [], "rx": bytearray(), "tx": [], "done": None}
    for line in lines:
        parsed = parse_line(line)
        if parsed is None:
            continue
        ms, kind, rest = parsed
        if kind == "RX":
            out["rx"] += rx_bytes(rest)
            out["events"].append({"ms": ms, "kind": kind, "len": int(rest.split(",", 1)[0])})
        elif kind == "TX":
            out["tx"].append({"ms": ms, "hex": rx_bytes(rest).hex()})
        else:
            out["events"].append({"ms": ms, "kind": kind, "detail": rest})
        if kind == "DONE":
            out["done"] = rest
    return out


def wait_for_port(pattern: str, timeout: float) -> str:
    """Return the port; a glob pattern is polled until exactly one device matches."""
    if not any(c in pattern for c in "*?["):
        return pattern
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        found = sorted(glob.glob(pattern))
        if len(found) == 1:
            return found[0]
        if len(found) > 1:
            raise SystemExit(f"Observed: several ports match {pattern}: {found}. Do: pass one exact --port.")
        time.sleep(0.2)
    raise SystemExit(f"Observed: no port matched {pattern} within {timeout:.0f} s. Possible cause: board not "
                     "booted into the probe firmware. Do: press RESET and rerun.")


def reset_board(port) -> None:
    """Classic esptool-style reset via RTS (EN). Works on USB-UART bridges [UNVERIFIED on Mosaico]."""
    port.dtr = False
    port.rts = True
    time.sleep(0.1)
    port.rts = False


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", required=True,
                    help="serial device, or a quoted glob such as '/dev/cu.usbmodem*' to wait for it to appear")
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("--timeout", type=float, default=120.0, help="give up after this many seconds")
    ap.add_argument("--reset", action="store_true", help="pulse RTS to reboot the board before reading")
    ap.add_argument("--out-dir", default="captures/esp32")
    ap.add_argument("--experiment", default="009", help="experiment number recorded in the .json")
    ap.add_argument("--from-log", help="rebuild .bin/.json from an existing .log instead of reading a port")
    a = ap.parse_args()

    if a.from_log:
        log_path = Path(a.from_log)
        lines = [l.split(" ", 1)[1] if " " in l else l
                 for l in log_path.read_text(encoding="utf-8").splitlines()]
        stem = log_path.name.removesuffix(".log")
        return write_outputs(log_path.parent, stem, log_path, lines, None, "(from log)", a.experiment)

    import serial  # pyserial; imported here so tests run without it

    stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    out_dir = Path(a.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    log_path = out_dir / f"esp32-probe-{stamp}.log"
    started = utc_now()
    raw_lines = []
    a.port = wait_for_port(a.port, a.timeout)
    print(f"using {a.port}")
    with serial.Serial(a.port, a.baud, timeout=0.5) as port, open(log_path, "x", encoding="utf-8") as log:
        if a.reset:
            reset_board(port)
        deadline = time.monotonic() + a.timeout
        while time.monotonic() < deadline:
            try:
                chunk = port.readline()
            except serial.SerialException as e:
                print(f"Observed: serial read failed ({e}). Possible cause: the board was powered off or "
                      "rebooted. Do: outputs are still written below; power the board on to rerun.",
                      file=sys.stderr)
                break
            if not chunk:
                continue
            line = mask_macs(chunk.decode("utf-8", errors="replace").rstrip("\r\n"))
            raw_lines.append(line)
            log.write(f"{utc_now()} {line}\n")
            log.flush()
            print(line)
            if line.startswith("P210R,") and ",DONE," in line:
                break

    return write_outputs(out_dir, f"esp32-probe-{stamp}", log_path, raw_lines, started, a.port, a.experiment)


def write_outputs(out_dir: Path, stem: str, log_path: Path, raw_lines: list, started, port: str,
                  experiment: str) -> int:
    """Writes <stem>.bin (RX bytes) and <stem>.json (summary); never overwrites."""
    result = collect(raw_lines)
    rx = bytes(result["rx"])
    bin_path = out_dir / f"{stem}.bin"
    with open(bin_path, "xb") as f:
        f.write(rx)
    meta = {"experiment": experiment, "tool": "esp32_serial_log.py", "started_utc": started,
            "ended_utc": utc_now(), "port": port, "done": result["done"], "events": result["events"],
            "tx": result["tx"], "rx_bytes": len(rx), "rx_sha256": hashlib.sha256(rx).hexdigest(),
            "log_sha256": hashlib.sha256(log_path.read_bytes()).hexdigest(), "ppvp": summarize(rx)}
    json_path = out_dir / f"{stem}.json"
    with open(json_path, "x", encoding="utf-8") as f:
        json.dump(meta, f, indent=2)
    print(f"wrote {log_path}\nwrote {bin_path} ({len(rx)} B)\nwrote {json_path}")
    print(f"PPVP frames: {len(meta['ppvp']['frames'])}, raw PPVP: {meta['ppvp']['is_raw_ppvp']}, "
          f"info: {meta['ppvp']['info']}")
    if result["done"] is None:
        print("Observed: no DONE line in the log. Possible cause: the board was powered off, rebooted, or is "
              "not running the probe firmware. Do: check the .log, power-cycle the board, and rerun.",
              file=sys.stderr)
        return 4
    return 0 if rx else 3

if __name__ == "__main__":
    sys.exit(main())

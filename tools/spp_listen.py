#!/usr/bin/env python3
"""Experiments 003-005: RFCOMM (SPP) session to the printer from macOS.

Opens an RFCOMM channel with IOBluetooth and records every byte the printer
sends for --seconds, then closes. By default nothing is sent. The only write
path is --probe, which sends one of the fixed schedules in PROBES (seconds
after open, frame). Every frame there was observed from the iOS app in Exp 002:
  keepalive    PPVP keepalive 03 00 00 00 00 00 00 00 once at 0.5 s
  keepalive3   the same frame at 5, 10 and 15 s (Android read-timeout timing)
  iap2-detect  iAP2 link detect FF 55 02 00 EE 10 once at 0.5 s
No other frame can be sent, so this tool cannot start a print or touch firmware.

Outputs (never overwritten; names carry a UTC timestamp):
  <out-dir>/spp-listen-<UTC>.bin   raw bytes received, unmodified
  <out-dir>/spp-listen-<UTC>.json  metadata: UTC times, status, chunks, SHA-256,
                                   optional SDP records, PPVP frame summary
With --sdp and no --channel, the SDP channel of --service is used: "spp" = Serial Port
(0x1101, default) or "iap2" = the printer's iAP2 record (Exp 019a: listen-only there).
Exit codes: 0 data received, 2 channel open/SDP/write failed, 3 opened but no data.
"""
import argparse
import hashlib
import json
import sys
import time
from datetime import datetime, timezone
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ppvp_frames  # noqa: E402

K_IORETURN_SUCCESS = 0
KEEPALIVE = bytes.fromhex("0300000000000000")  # PPVP type 0x03, no payload
IAP2_DETECT = bytes.fromhex("ff550200ee10")     # iAP2 link-layer detect
PROBES = {
    "keepalive": [(0.5, KEEPALIVE)],
    "keepalive3": [(5.0, KEEPALIVE), (10.0, KEEPALIVE), (15.0, KEEPALIVE)],
    "iap2-detect": [(0.5, IAP2_DETECT)],
}
SERIAL_PORT_UUID = "00001101"
IAP2_UUID = "00000000decafadedecadeafdecacaff"
SERVICES = {"spp": SERIAL_PORT_UUID, "iap2": IAP2_UUID}


def utc_now() -> str:
    return datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%S.%fZ")


def address_suffix(address: str) -> str:
    """Keep only the last two octets so metadata never holds the full BD_ADDR."""
    parts = address.replace("-", ":").upper().split(":")
    return "xx:xx:xx:xx:" + ":".join(parts[-2:])


def safe_name(name: str, address: str) -> str:
    """IOBluetooth reports the BD_ADDR as the name of unnamed devices; mask it."""
    norm = lambda s: s.replace("-", "").replace(":", "").upper()  # noqa: E731
    return address_suffix(address) if norm(address) in norm(name) else name


def summarize(data: bytes) -> dict:
    """Parse received bytes as PPVP frames; decode the info frame if present."""
    frames, broken_at = [], None
    for off, fr in ppvp_frames.frames(data):
        if fr is None:
            broken_at = off
            break
        typ, p1, p2, p3, pay = fr
        frames.append({"off": off, "type": typ, "p1": p1, "p2": p2, "p3": p3,
                       "len": len(pay), "head": pay[:16].hex()})
    info = next((f for f in frames if f["type"] == 0x02), None)
    decoded = None
    if info is not None:
        decoded = {"firmware": f"{info['p1']}.{info['p2']}", "type_id": info["p3"]}
    return {"frames": frames, "framing_breaks_at": broken_at, "info": decoded,
            "is_raw_ppvp": bool(frames) and broken_at is None}


def to_bytes(data, length: int) -> bytes:
    """IOBluetooth hands the payload as bytes or a sequence of ints."""
    if isinstance(data, (bytes, bytearray, memoryview)):
        return bytes(data[:length])
    if hasattr(data, "as_buffer"):
        return bytes(data.as_buffer(length))
    return bytes(list(data)[:length])


def build_delegate(record: dict):
    """Create the NSObject delegate lazily so tests can import this module anywhere."""
    from Foundation import NSObject

    class ListenDelegate(NSObject):
        def rfcommChannelData_data_length_(self, channel, data, length):
            chunk = to_bytes(data, length)
            record["chunks"].append((time.monotonic(), chunk))

        def rfcommChannelOpenComplete_status_(self, channel, status):
            record["events"].append({"t": utc_now(), "event": "open_complete", "status": int(status)})

        def rfcommChannelClosed_(self, channel):
            record["events"].append({"t": utc_now(), "event": "closed_by_peer_or_stack"})
            record["closed"] = True

    return ListenDelegate.alloc().init()


def pump(seconds: float, stop=lambda: False) -> None:
    from Foundation import NSDate, NSRunLoop
    deadline = time.monotonic() + seconds
    while time.monotonic() < deadline and not stop():
        NSRunLoop.currentRunLoop().runUntilDate_(NSDate.dateWithTimeIntervalSinceNow_(0.1))


SDP_UINT, SDP_INT, SDP_UUID, SDP_STR, SDP_BOOL, SDP_SEQ, SDP_ALT, SDP_URL = 1, 2, 3, 4, 5, 6, 7, 8


def sdp_value(el):
    """Convert an IOBluetoothSDPDataElement into plain Python values (UUIDs as hex)."""
    kind = el.getTypeDescriptor()
    if kind in (SDP_UINT, SDP_INT, SDP_BOOL):
        return int(el.getNumberValue())
    if kind == SDP_UUID:
        return bytes(el.getUUIDValue()).hex()
    if kind in (SDP_STR, SDP_URL):
        return str(el.getStringValue())
    if kind in (SDP_SEQ, SDP_ALT):
        return [sdp_value(x) for x in el.getArrayValue()]
    return None


def rfcomm_channel(protocol_list) -> "int | None":
    """Find the RFCOMM (UUID 0x0003) channel in a ProtocolDescriptorList value."""
    for proto in protocol_list or []:
        if isinstance(proto, list) and len(proto) >= 2 and str(proto[0]).endswith("0003") \
                and len(str(proto[0])) in (4, 8) and isinstance(proto[1], int):
            return proto[1]
    return None


def service_channel(records: list, uuid: str) -> "int | None":
    for r in records:
        if r.get("service_classes") == uuid or uuid in (r.get("service_classes") or []):
            return r.get("rfcomm_channel")
    return None


def serial_port_channel(records: list) -> "int | None":
    return service_channel(records, SERIAL_PORT_UUID)


def sdp_records(device, wait: float) -> list:
    status = device.performSDPQuery_(None)
    if status != K_IORETURN_SUCCESS:
        print(f"SDP query returned status 0x{status & 0xFFFFFFFF:08X}; using cached records", file=sys.stderr)
    pump(wait)
    out = []
    for rec in device.services() or []:
        attrs = {int(k): sdp_value(v) for k, v in (rec.attributes() or {}).items()}
        out.append({"name": attrs.get(0x0100), "service_classes": attrs.get(0x0001),
                    "rfcomm_channel": rfcomm_channel(attrs.get(0x0004)),
                    "attributes": {f"0x{k:04X}": v for k, v in sorted(attrs.items())}})
    return out


def write_outputs(out_dir: Path, stamp: str, raw: bytes, meta: dict) -> tuple:
    out_dir.mkdir(parents=True, exist_ok=True)
    bin_path = out_dir / f"spp-listen-{stamp}.bin"
    json_path = out_dir / f"spp-listen-{stamp}.json"
    meta["bytes"] = len(raw)
    meta["sha256"] = hashlib.sha256(raw).hexdigest()
    meta["ppvp"] = summarize(raw)
    with open(bin_path, "xb") as f:
        f.write(raw)
    with open(json_path, "x", encoding="utf-8") as f:
        json.dump(meta, f, indent=2)
    return bin_path, json_path


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--address", required=True, help="printer BD_ADDR, e.g. 00-11-22-33-44-55")
    ap.add_argument("--channel", type=int, help="RFCOMM channel (not fixed); default: SDP Serial Port, needs --sdp")
    ap.add_argument("--seconds", type=float, default=20.0, help="listen duration after open")
    ap.add_argument("--service", choices=sorted(SERVICES), default="spp",
                    help="which SDP record picks the channel when --channel is not given")
    ap.add_argument("--sdp", action="store_true", help="run an SDP query first and record services")
    ap.add_argument("--sdp-only", action="store_true", help="run the SDP query and exit; no RFCOMM channel")
    ap.add_argument("--probe", choices=sorted(PROBES), help="send one fixed probe schedule (see top of file)")
    ap.add_argument("--out-dir", default="captures/bluetooth")
    a = ap.parse_args()
    schedule = PROBES.get(a.probe, [])
    if schedule and a.seconds <= schedule[-1][0]:
        ap.error(f"--seconds must exceed the last probe time ({schedule[-1][0]} s)")

    from IOBluetooth import IOBluetoothDevice

    stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    meta = {"experiment": "003" if not a.probe else "004/005", "probe": a.probe, "tool": "spp_listen.py", "started_utc": utc_now(),
            "address": address_suffix(a.address), "channel": a.channel,
            "listen_seconds": a.seconds, "events": [], "chunks": [], "closed": False,
            "sent": []}
    device = IOBluetoothDevice.deviceWithAddressString_(a.address)
    if device is None:
        print("Observed: IOBluetooth could not parse the address. Possible cause: wrong format. "
              "Do: use 00-11-22-33-44-55 or 00:11:22:33:44:55.", file=sys.stderr)
        return 2
    meta["device_name"] = safe_name(str(device.name() or ""), a.address)
    meta["paired_before"] = bool(device.isPaired())
    if a.sdp or a.sdp_only:
        meta["sdp"] = sdp_records(device, 6.0)
        for r in meta["sdp"]:
            print(f"SDP: name={r['name']!r} classes={r['service_classes']} rfcomm={r['rfcomm_channel']}")
    if a.sdp_only:
        device.closeConnection()
        meta["ended_utc"] = utc_now()
        _b, json_path = write_outputs(Path(a.out_dir), stamp, b"", meta)
        print(f"wrote {json_path}")
        return 0
    if a.channel is None:
        a.channel = service_channel(meta.get("sdp", []), SERVICES[a.service])
        meta["channel"] = a.channel
        meta["service"] = a.service
        if a.channel is None:
            print("Observed: no RFCOMM channel chosen. Possible cause: --channel missing and SDP returned no "
                  f"{a.service} record. Do: pass --sdp, or --channel N from a --sdp-only run.", file=sys.stderr)
            device.closeConnection()
            return 2
        print(f"Using SDP {a.service} channel {a.channel}")

    delegate = build_delegate(meta)
    status, channel = device.openRFCOMMChannelSync_withChannelID_delegate_(None, a.channel, delegate)
    meta["open_status"] = f"0x{status & 0xFFFFFFFF:08X}"
    t0 = time.monotonic()
    rc = 0
    if status != K_IORETURN_SUCCESS or channel is None:
        print(f"Observed: RFCOMM open failed with status {meta['open_status']}. Possible cause: printer "
              "off, connected to the iPhone, or not paired with this Mac. Do: turn off Bluetooth on the "
              "iPhone, power-cycle the printer, then retry.", file=sys.stderr)
        rc = 2
    else:
        mode = f"with probe {a.probe}" if a.probe else "(no data will be sent)"
        print(f"RFCOMM channel {a.channel} open; listening {a.seconds:.0f} s {mode}")
        for at, frame in schedule:
            pump(at - (time.monotonic() - t0), stop=lambda: meta["closed"])
            if meta["closed"]:
                print("Observed: link closed before a probe frame was due. Remaining probes not sent.",
                      file=sys.stderr)
                break
            wst = channel.writeSync_length_(frame, len(frame))
            meta["sent"].append({"t_rel_s": round(time.monotonic() - t0, 3), "hex": frame.hex(),
                                 "status": f"0x{wst & 0xFFFFFFFF:08X}"})
            print(f"sent {frame.hex(' ')} at {meta['sent'][-1]['t_rel_s']} s, status 0x{wst & 0xFFFFFFFF:08X}")
            if wst != K_IORETURN_SUCCESS:
                print("Observed: probe write failed. Possible cause: link dropped. Do: check the "
                      "events in the JSON before retrying.", file=sys.stderr)
                rc = 2
                break
        pump(a.seconds - (time.monotonic() - t0), stop=lambda: meta["closed"])
        if not meta["closed"]:
            channel.closeChannel()
        device.closeConnection()

    chunks = meta.pop("chunks")
    raw = b"".join(c for _t, c in chunks)
    meta["chunks"] = [{"t_rel_s": round(t - t0, 3), "len": len(c), "head": c[:16].hex()} for t, c in chunks]
    meta["ended_utc"] = utc_now()
    if rc == 0 and not raw:
        print("Observed: channel opened but the printer sent nothing. Possible cause: the printer waits "
              f"for the host to speak first, or channel {a.channel} is not the PPVP endpoint. Do: record this "
              "result in EVIDENCE_LOG Experiment 003; do not send guessed frames.", file=sys.stderr)
        rc = 3
    bin_path, json_path = write_outputs(Path(a.out_dir), stamp, raw, meta)
    print(f"wrote {bin_path} ({len(raw)} B, sha256 {meta['sha256']})")
    print(f"wrote {json_path}")
    s = meta["ppvp"]
    print(f"PPVP frames: {len(s['frames'])}, raw PPVP: {s['is_raw_ppvp']}, info: {s['info']}")
    return rc


if __name__ == "__main__":
    sys.exit(main())

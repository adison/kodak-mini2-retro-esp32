#!/usr/bin/env python3
"""Passive BLE advertisement scan. Does not connect or write to devices."""
import argparse
import asyncio
from bleak import BleakScanner

async def main(seconds: float) -> None:
    seen = {}

    def callback(device, adv):
        key = device.address
        seen[key] = {
            "name": device.name or adv.local_name or "(no name)",
            "rssi": adv.rssi,
            "uuids": adv.service_uuids or [],
            "manufacturer_data": {
                str(k): v.hex() for k, v in (adv.manufacturer_data or {}).items()
            },
            "service_data": {
                str(k): v.hex() for k, v in (adv.service_data or {}).items()
            },
        }

    scanner = BleakScanner(detection_callback=callback)
    print(f"Scanning BLE advertisements for {seconds:.1f}s (passive; no connection)...")
    await scanner.start()
    await asyncio.sleep(seconds)
    await scanner.stop()

    if not seen:
        print("No BLE advertisements observed. This does NOT rule out Bluetooth Classic SPP.")
        return

    for address, item in sorted(seen.items()):
        print(f"\nAddress: {address}")
        print(f"  Name: {item['name']}")
        print(f"  RSSI: {item['rssi']}")
        print(f"  Service UUIDs: {item['uuids']}")
        print(f"  Manufacturer data: {item['manufacturer_data']}")
        print(f"  Service data: {item['service_data']}")

if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--seconds", type=float, default=20)
    args = parser.parse_args()
    asyncio.run(main(args.seconds))

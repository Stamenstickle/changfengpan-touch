"""Flash a verified release; --check never opens a serial port. Python 3.10+."""
import argparse
import hashlib
import importlib.metadata
import json
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]


def verified_files():
    manifest = json.loads((ROOT / "firmware/manifest.json").read_text(encoding="utf-8"))
    expected = {"full.bin", "bootloader.bin", "partition-table.bin",
                "ota_data_initial.bin", "mahjong_brookesia.bin"}
    if set(manifest["files"]) != expected or manifest["target"] != "esp32s3":
        raise ValueError("Unexpected firmware manifest")
    for name, record in manifest["files"].items():
        data = (ROOT / "firmware" / name).read_bytes()
        if len(data) != record["size"] or hashlib.sha256(data).hexdigest() != record["sha256"]:
            raise ValueError("Firmware verification failed: " + name)
    full = (ROOT / "firmware/full.bin").read_bytes()
    offsets = {"0x0": "bootloader.bin", "0x8000": "partition-table.bin",
               "0xd000": "ota_data_initial.bin", "0x20000": "mahjong_brookesia.bin"}
    if manifest["flash_files"] != offsets:
        raise ValueError("Unexpected flash offsets")
    for offset, name in offsets.items():
        data = (ROOT / "firmware" / name).read_bytes()
        start = int(offset, 0)
        if full[start:start + len(data)] != data:
            raise ValueError("Merged image mismatch: " + name)
    if full[0] != 0xE9 or int.from_bytes(full[12:14], "little") != 9 or full[3] >> 4 != 4:
        raise ValueError("Expected ESP32-S3 / 16 MB image")
    if full[0x9000:0xd000] != b"\xff" * 0x4000:
        raise ValueError("Merged image contains NVS data; refusing release")
    return manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="Verify release files only; no USB access")
    parser.add_argument("--port", help="For example COM9 or /dev/ttyACM0")
    parser.add_argument("--mode", choices=("install", "update"),
                        help="install replaces firmware and clears NVS; update keeps data")
    parser.add_argument("--baud", type=int, choices=(115200, 460800, 921600), default=460800)
    args = parser.parse_args()
    verified_files()
    print("Release image hashes and layout verified.", flush=True)
    if args.check:
        return
    if not args.port or not args.mode:
        parser.error("Flashing requires both --port and --mode. See docs/FLASHING.zh_CN.md")
    try:
        version = importlib.metadata.version("esptool")
    except importlib.metadata.PackageNotFoundError:
        raise SystemExit('Install first: python -m pip install -r release/requirements-flash.txt')
    if version != "4.12.0":
        raise SystemExit('Use esptool 4.12.0: python -m pip install -r release/requirements-flash.txt')
    # --chip rejects a different ESP family. Exact board model must be checked by the user.
    base = [sys.executable, "-m", "esptool", "--chip", "esp32s3", "--port", args.port,
            "--baud", str(args.baud), "--before", "default_reset", "--after", "hard_reset"]

    def run(*tail):
        subprocess.run(base + list(map(str, tail)), check=True)

    if args.mode == "update":
        # Reject unknown layouts/OTA selection instead of overwriting another project's app.
        with tempfile.TemporaryDirectory(prefix="changfengpan-check-") as tmp:
            table, ota = Path(tmp) / "partitions.bin", Path(tmp) / "otadata.bin"
            run("read_flash", "0x8000", "0xc00", table)
            if table.read_bytes() != (ROOT / "firmware/partition-table.bin").read_bytes():
                raise SystemExit("Partition mismatch. Nothing written. Use install only if replacing the system.")
            run("read_flash", "0xd000", "0x2000", ota)
            if ota.read_bytes() != (ROOT / "firmware/ota_data_initial.bin").read_bytes():
                raise SystemExit("Non-factory OTA selection. Nothing written; application-only update cannot select factory.")
        address, image = "0x20000", ROOT / "firmware/mahjong_brookesia.bin"
        print("Update: writing factory application only; NVS and other partitions stay intact.", flush=True)
    else:
        address, image = "0x0", ROOT / "firmware/full.bin"
        print("Install: replacing bootloader/table/app/OTA selection and clearing NVS (game, Wi-Fi, binding).", flush=True)
    run("write_flash", "--flash_mode", "dio", "--flash_size", "16MB", "--flash_freq", "80m", address, image)
    run("verify_flash", address, image)
    print("Flash verified. Device reset. See docs/USAGE.zh_CN.md for first use.", flush=True)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError, subprocess.CalledProcessError) as error:
        raise SystemExit(str(error))

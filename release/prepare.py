"""Build local source/full release ZIPs from a verified matching firmware archive."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import re
import shutil
import sys
import zipfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from package_firmware import source_hash, verify

DOCUMENTS = ("FLASHING.zh_CN.md", "USAGE.zh_CN.md", "BUILD.zh_CN.md",
             "RELEASE.zh_CN.md", "THIRD_PARTY.zh_CN.md", "XIAOZHI_ROLE.zh_CN.md", "WIRELESS_RIICHI.zh_CN.md", "WIRELESS_RIICHI.md", "FONT-OFL.txt")
FIRMWARE = ("full.bin", "mahjong_brookesia.bin", "bootloader.bin",
            "partition-table.bin", "ota_data_initial.bin")


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def copy_source(destination):
    for folder in ("main", "components", "tests", "tools", "release", "accessories"):
        shutil.copytree(ROOT / folder, destination / folder,
                        ignore=shutil.ignore_patterns("__pycache__", "*.pyc", "build", "managed_components", "sdkconfig", "sdkconfig.old"))
    for name in ("CMakeLists.txt", "sdkconfig.defaults", "partitions.csv", "dependencies.lock",
                 "LICENSE", ".gitignore", "README.md", "README.zh_CN.md"):
        shutil.copy2(ROOT / name, destination / name)
    (destination / "docs").mkdir()
    for name in DOCUMENTS:
        shutil.copy2(ROOT / "docs" / name, destination / "docs" / name)


def copy_dependency_notices(destination, archive):
    # Use actual component paths from the matching build. No cached binaries/logs.
    project_file = archive.parents[1] / "project_description.json"
    if not project_file.exists():
        project_file = ROOT / "build/project_description.json"
    project = json.loads(project_file.read_text(encoding="utf-8"))
    recorded = {}
    for entry in project["build_component_info"].values():
        component = Path(entry["dir"])
        if component.parent != ROOT / "managed_components":
            continue
        notices = [p for p in component.rglob("*") if p.is_file() and
                   p.name.upper().startswith(("LICENSE", "LICENCE", "COPYING", "NOTICE"))]
        for notice in notices:
            target = destination / "licenses/managed" / component.name / notice.relative_to(component)
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(notice, target)
        recorded[component.name] = len(notices)
    if not recorded:
        raise ValueError("No managed dependency notices found; use the matching build environment")
    (destination / "licenses/managed/index.json").write_text(json.dumps(recorded, indent=2) + "\n", encoding="utf-8")
    idf = Path(project["idf_path"])
    sdk_license = idf / "LICENSE"
    if not sdk_license.is_file():
        raise ValueError("ESP-IDF license missing")
    target = destination / "licenses/esp-idf/LICENSE"
    target.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(sdk_license, target)
    for entry in project["build_component_info"].values():
        component = Path(entry["dir"])
        if not component.is_relative_to(idf / "components"):
            continue
        for notice in component.rglob("*"):
            if notice.is_file() and notice.name.upper().startswith(("LICENSE", "LICENCE", "COPYING", "NOTICE")):
                target = destination / "licenses/esp-idf/components" / component.name / notice.relative_to(component)
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(notice, target)
    return recorded


def scan_public_tree(destination, secret_file):
    # Report locations only, never print credential contents.
    # Crypto libraries embed PEM header labels alone. Require a real body/footer,
    # not those public parser strings, before treating one as a private key.
    patterns = [rb"-----BEGIN (?:RSA |EC |OPENSSH )?PRIVATE KEY-----\r?\n[A-Za-z0-9+/=\r\n]{40,}-----END (?:RSA |EC |OPENSSH )?PRIVATE KEY-----",
                rb"\b(?:fapc_|ghp_|github_pat_)[A-Za-z0-9_-]{15,}",
                rb"\bsk-[A-Za-z0-9_-]{20,}"]
    private_values = []
    if secret_file:
        private_values = [line for line in secret_file.read_bytes().splitlines() if len(line) >= 4]
    for file in destination.rglob("*"):
        if not file.is_file():
            continue
        data = file.read_bytes()
        if any(re.search(pattern, data) for pattern in patterns) or any(value in data for value in private_values):
            raise ValueError("Credential candidate in release: " + file.relative_to(destination).as_posix())
        if file.suffix.lower() in (".exe", ".dll", ".elf", ".map", ".log"):
            raise ValueError("Unexpected local/debug artifact: " + file.relative_to(destination).as_posix())


def finalize(destination, version, kind, manifest):
    files = {p.relative_to(destination).as_posix(): {"size": p.stat().st_size, "sha256": sha(p)}
             for p in sorted(destination.rglob("*")) if p.is_file()}
    record = {"version": version, "kind": kind, "created_utc": datetime.now(timezone.utc).isoformat(),
              "firmware_full_sha256": manifest["full_image_sha256"],
              "firmware_source_sha256": manifest["source_sha256"],
              "matching_elf_sha256": manifest["files"]["mahjong_brookesia.elf"]["sha256"],
              "files": files}
    (destination / "release-manifest.json").write_text(json.dumps(record, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    files["release-manifest.json"] = {"sha256": sha(destination / "release-manifest.json")}
    (destination / "SHA256SUMS").write_text("".join(f'{value["sha256"]}  {name}\n' for name, value in sorted(files.items())), encoding="utf-8")
    output = Path(str(destination) + ".zip")
    if output.exists():
        raise FileExistsError(output)
    with zipfile.ZipFile(output, "x", zipfile.ZIP_DEFLATED, compresslevel=9) as bundle:
        for path in sorted(destination.rglob("*")):
            if path.is_file():
                bundle.write(path, (Path(destination.name) / path.relative_to(destination)).as_posix())
    with zipfile.ZipFile(output) as bundle:
        if bundle.testzip() is not None:
            raise ValueError("ZIP integrity check failed")
    print(output, sha(output), flush=True)
    return output


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--archive", type=Path, required=True)
    parser.add_argument("--version", required=True)
    parser.add_argument("--private-values-file", type=Path, help="Optional private values to exclude; file is never copied")
    args = parser.parse_args()
    if not re.fullmatch(r"[0-9A-Za-z][0-9A-Za-z._-]*", args.version):
        parser.error("Invalid version")
    archive = args.archive.resolve()
    manifest = verify(archive)
    if source_hash() != manifest["source_sha256"]:
        raise ValueError("Application source no longer matches the firmware archive")
    dist = ROOT / "dist"
    dist.mkdir(exist_ok=True)
    full = dist / ("changfengpan-touch-" + args.version)
    source = dist / (full.name + "-source")
    for path in (full, source, Path(str(full) + ".zip"), Path(str(source) + ".zip")):
        if path.exists():
            raise FileExistsError("Refusing to overwrite existing delivery: " + str(path))
    full.mkdir()
    copy_source(full)
    notices = copy_dependency_notices(full, archive)
    print("Managed components / license files:", len(notices), sum(notices.values()), flush=True)
    # Verify copied application inputs, not only the original workspace.
    import package_firmware
    original_root = package_firmware.ROOT
    try:
        package_firmware.ROOT = full
        if package_firmware.source_hash() != manifest["source_sha256"]:
            raise ValueError("Copied source differs from the firmware source")
    finally:
        package_firmware.ROOT = original_root
    shutil.copytree(full, source)
    (full / "firmware").mkdir()
    for name in FIRMWARE:
        shutil.copy2(archive / name, full / "firmware" / name)
    public_manifest = {key: manifest[key] for key in ("target", "idf", "source_sha256", "full_image_sha256", "flash_files")}
    public_manifest["files"] = {name: manifest["files"][name] for name in FIRMWARE}
    public_manifest["validation"] = {"host_gate": "passed", "factory_update_and_startup": "passed",
                                     "blank_device_full_install": "not_tested", "riichi_audio_on_device": "not_tested"}
    (full / "firmware/manifest.json").write_text(json.dumps(public_manifest, indent=2) + "\n", encoding="utf-8")
    subprocess_args = [sys.executable, str(full / "release/flash.py"), "--check"]
    import subprocess
    subprocess.run(subprocess_args, check=True)
    for path in (full, source):
        scan_public_tree(path, args.private_values_file)
    outputs = [finalize(full, args.version, "complete", manifest), finalize(source, args.version, "source", manifest)]
    (dist / ("SHA256SUMS-" + args.version + ".txt")).write_text(
        "".join(f"{sha(path)}  {path.name}\n" for path in outputs), encoding="utf-8")


if __name__ == "__main__":
    main()

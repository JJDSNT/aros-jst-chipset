#!/usr/bin/env python3
"""Download pinned originals and reproduce the WHDLoad install's raw Disk.1 layout."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import struct
import subprocess
import tempfile
import time
import urllib.error
import urllib.request

ROOT = Path(__file__).resolve().parents[2]
WORK = ROOT / ".work/state-of-the-art"


def verify(data, spec, name):
    if len(data) != spec["size"] or hashlib.sha256(data).hexdigest() != spec["sha256"]:
        raise RuntimeError(f"Pinned size/hash mismatch: {name}")
    return data


def fetch(name, spec, cache):
    path = cache / name
    if path.exists():
        verify(path.read_bytes(), spec, name)
        return path
    # The Spaceballs server answers 403 to requests without an Accept header.
    request = urllib.request.Request(spec["url"], headers={
        "User-Agent": "aros-jst-chipset-example/1", "Accept": "*/*"})
    print(f"Downloading {spec['url']}", flush=True)
    for attempt in range(3):
        try:
            with urllib.request.urlopen(request, timeout=45) as response:
                data = response.read(spec["size"] + 1)
            break
        except OSError as error:
            if attempt == 2 or isinstance(error, urllib.error.HTTPError) and error.code < 500:
                raise RuntimeError(f"Could not download {spec['url']} ({error}).\n"
                                   f"Download it yourself, save it as {path} and retry.") from error
            time.sleep(3)
    verify(data, spec, name)
    with tempfile.NamedTemporaryFile(dir=cache, delete=False) as stream:
        temporary = Path(stream.name)
        stream.write(data)
    temporary.replace(path)
    return path


def crc16_ibm(data):
    """The non-cryptographic CRC-16/ARC used by JST's resload_CRC16."""
    crc = 0
    for value in data:
        crc ^= value
        for _ in range(8):
            crc = (crc >> 1) ^ 0xa001 if crc & 1 else crc >> 1
    return crc


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=WORK / "ready")
    args = parser.parse_args()
    subprocess.run(["sh", str(ROOT / "scripts/disk-check.sh"), str(WORK)], check=True)
    for tool in ("lhasa", "xdms"):
        if shutil.which(tool) is None:
            raise RuntimeError(f"Install {tool} before preparing the example")
    lock_path = Path(__file__).with_name("sources.lock.json")
    lock = json.loads(lock_path.read_text())
    cache = WORK / "downloads"
    cache.mkdir(parents=True, exist_ok=True)
    inputs = {name: fetch(name, spec, cache) for name, spec in lock["artifacts"].items()}
    if not re.search(r"^State Of The Art\s*$", inputs["whdlist.txt"].read_text(), re.M | re.I):
        raise RuntimeError("Selected JST compatibility list does not contain the demo")
    archive = inputs["Spaceballs_StateOfTheArt.lha"]
    extracted = {}
    for name in ("slave", "slave_source"):
        spec = lock["derived"][name]
        # lhasa's quiet print command emits only the selected member. Hash
        # validation also rejects other LHA tools' text banners/conversion.
        data = subprocess.check_output(["lhasa", "pq", str(archive), spec["member"]])
        extracted[name] = verify(data, spec, name)
    if b":Copyright.\tPublic Domain" not in extracted["slave_source"]:
        raise RuntimeError("Slave source no longer contains the inspected public-domain declaration")
    disk = WORK / "Disk.1"
    if not disk.exists():
        temporary = WORK / "Disk.1.tmp"
        subprocess.run(["xdms", "u", str(inputs["spb-sota.dms"]), "+" + str(temporary)], check=True)
        verify(temporary.read_bytes(), lock["derived"]["disk"], "Disk.1")
        temporary.replace(disk)
    disk_data = verify(disk.read_bytes(), lock["derived"]["disk"], "Disk.1")
    # The slave first loads two 5632-byte tracks to $3ec00, then identifies
    # the 512 bytes at $3f000. This checks the selected original, not a patch.
    identity_crc = crc16_ibm(disk_data[0x400:0x600])
    if identity_crc != 0x5901:
        raise RuntimeError("Original disk does not match the slave's normal-version CRC")
    slave = extracted["slave"]
    base = slave.index(b"WHDLOADS") - 4
    api, flags, chip = struct.unpack_from(">HHI", slave, base + 12)
    expansion = struct.unpack_from(">I", slave, base + 32)[0]
    key = slave[base + 31]
    if (api, flags, chip, expansion, key) != (10, 7, 0xfc000, 0x1000, 0x59):
        raise RuntimeError("Unexpected slave header")
    output = args.output.resolve()
    command_dir = output / "C"
    demo_dir = output / "Demos/StateOfTheArt"
    command_dir.mkdir(parents=True, exist_ok=True)
    demo_dir.mkdir(parents=True, exist_ok=True)
    shutil.copy2(inputs["jst"], command_dir / "JST")
    shutil.copy2(inputs["JST-LICENSE.txt"], command_dir / "JST.LICENSE.txt")
    (demo_dir / "StateOfTheArt.Slave").write_bytes(slave)
    shutil.copy2(disk, demo_dir / "Disk.1")
    shutil.copy2(inputs["whdlist.txt"], demo_dir / "JST-compatibility.txt")
    (WORK / "stateoftheart.asm").write_bytes(extracted["slave_source"])
    report = {
        "asset_preparation": "complete", "integration_qualification": "not implied by asset preparation",
        "jst_version": lock["jst_version"], "jst_revision": lock["jst_revision"],
        "slave_version": "1.3 (2013-10-09)", "slave_api": api, "slave_flags": flags,
        "slave_chip_bytes": chip, "slave_expansion_bytes": expansion,
        "quit_key": "F10 (raw 0x59)", "disk_version_crc16_arc": f"{identity_crc:04x}",
        "artifacts": lock["artifacts"], "derived": lock["derived"],
        "tools": {name: str(Path(shutil.which(name)).resolve()) for name in ("lhasa", "xdms")},
        "redistribution": {
            "jst": "Permission notice inspected; retain C/JST.LICENSE.txt with copies.",
            "slave_source": "Supplied source explicitly declares Public Domain.",
            "installer_archive": "No blanket redistribution permission inferred for its other files; downloaded locally only.",
            "demo": "Original author download; no blanket redistribution grant established; downloaded locally only."
        }
    }
    (output / "provenance.json").write_text(json.dumps(report, indent=2) + "\n")
    print(f"Prepared local example: {output}")
    print("JST 7.3; slave 1.3/API 10; Disk.1 901120 bytes; normal-version CRC16 5901")


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, subprocess.CalledProcessError) as error:
        raise SystemExit(f"prepare: {error}")

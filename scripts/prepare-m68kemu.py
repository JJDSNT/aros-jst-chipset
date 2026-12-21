#!/usr/bin/env python3
"""Prepare a private module overlay; external source repositories remain read-only."""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import tarfile

ROOT = Path(__file__).resolve().parents[1]
WORK = ROOT / ".work/aros-codex/m68kemu"


def git(source, *args):
    return subprocess.check_output(["git", "-C", str(source), *args], text=True).strip()


def archive(source, revision, directory, prefix, destination):
    process = subprocess.Popen(["git", "-C", str(source), "archive", revision,
                                f"--prefix={prefix}", directory], stdout=subprocess.PIPE)
    try:
        with tarfile.open(fileobj=process.stdout, mode="r|") as stream:
            stream.extractall(destination, filter="data")
    finally:
        process.stdout.close()
        if process.wait() != 0:
            raise RuntimeError("Could not export pinned module sources")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--aros-source", type=Path,
                        default=Path.home() / "AROS-base-linux-x86_64-codex")
    parser.add_argument("--export-only", action="store_true")
    args = parser.parse_args()
    revision = (ROOT / "deps/aros.rev").read_text().strip()
    source = args.aros_source.resolve(strict=True)
    moira = source / "rom/m68kemu/Moira"
    entry = git(source, "ls-tree", revision, "rom/m68kemu/Moira").split()
    moira_revision = entry[2]
    if git(moira, "rev-parse", "HEAD") != moira_revision:
        raise RuntimeError("The read-only Moira checkout does not match the pinned module")
    pristine = WORK / "pristine"
    if not pristine.exists():
        pristine.mkdir(parents=True)
        archive(source, revision, "rom/m68kemu", "", pristine)
        archive(moira, moira_revision, "Moira", "rom/m68kemu/Moira/", pristine)
    overlay = WORK / "source"
    shutil.copytree(pristine, overlay, dirs_exist_ok=True)
    if not args.export_only:
        patch = ROOT / "integration/m68kemu/0001-explicit-chipset-provider.patch"
        subprocess.run(["patch", "--batch", "--forward", "-p1", "-i", str(patch)],
                       cwd=overlay, check=True)
        for name in ("m68kemu_provider.c", "m68kemu_provider.h"):
            shutil.copy2(ROOT / "integration/m68kemu" / name, overlay / "rom/m68kemu" / name)
    (WORK / "sources.json").write_text(json.dumps({
        "aros_revision": revision, "moira_revision": moira_revision,
        "read_only_source": str(source), "overlay": str(overlay),
    }, indent=2) + "\n")
    print(overlay)


if __name__ == "__main__":
    main()

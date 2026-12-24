#!/usr/bin/env python3
"""Check that each public function of chipset.library has an Autodoc that AROS's gendoc.py reads.

gendoc.py takes one block from each C file and knows only certain titles, exactly spelled.
With the path of gendoc.py as argument it is run as well.
"""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
TITLES = "NAME SYNOPSIS LOCATION FUNCTION INPUTS RESULT EXAMPLE NOTES BUGS SEE\\ ALSO".replace("\\ ", "_").split()


def main():
    listed = re.search(r"##begin cfunctionlist\n(.*?)##end", (ROOT / "native/chipset.conf").read_text(), re.S)[1]
    functions = [line.rsplit(" (", 1)[0] for line in listed.splitlines() if "ChipsetGetInterface" not in line]
    names, problems = [], []
    for prototype in functions:
        name = re.search(r"(\w+)\(", prototype)[1]
        names.append(name)
        path = ROOT / f"native/api/{name.lower()}.c"
        text = path.read_text() if path.exists() else ""
        blocks = re.findall(r"^/\*{77}\n(.*?)^\*{77}/\n", text, re.S | re.M)
        if len(blocks) != 1:
            problems.append(f"{name}: {len(blocks)} Autodocs in {path.name}")
            continue
        sections = re.split(r"^ {4}(\S.*)\n", blocks[0], flags=re.M)
        found = dict(zip(sections[1::2], sections[2::2]))
        problems += [f"{name}: unknown title {title}" for title in found if title.replace(" ", "_") not in TITLES]
        problems += [f"{name}: no {title}" for title in ("NAME", "SYNOPSIS", "LOCATION", "FUNCTION", "INPUTS") if title not in found]
        if found.get("NAME", "").strip() != name:
            problems.append(f"{name}: wrong name")
        if " ".join(found.get("SYNOPSIS", "").split()) != prototype:
            problems.append(f"{name}: the synopsis is not the prototype in chipset.conf")
        if prototype + "\n{" not in text:
            problems.append(f"{name}: the function is not the prototype in chipset.conf")
    for name in re.findall(r"(?<![/\w])(\w+)\(\)", "".join(path.read_text().split("SEE ALSO")[-1].split("****")[0]
                                                  for path in (ROOT / "native/api").glob("*.c") if "SEE ALSO" in path.read_text())):
        if name not in names:
            problems.append(f"SEE ALSO names {name}(), which does not exist")
    if len(sys.argv) > 1:
        with tempfile.TemporaryDirectory() as output:
            subprocess.run([sys.executable, "-I", sys.argv[1], ROOT / "native/api", output], check=True)
            guides = {path.stem for path in Path(output).glob("*.guide")}
            problems += [f"gendoc.py made no guide for {name}" for name in names if name not in guides]
    print("\n".join(problems) or f"Autodocs of {len(names)} functions: correct")
    sys.exit(bool(problems))


if __name__ == "__main__":
    main()

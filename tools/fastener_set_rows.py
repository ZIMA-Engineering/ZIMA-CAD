"""Prepare explicit full-thread screw rows for the native set catalogue tool."""
import argparse
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
TABLES = ROOT / "tools/data"
BASE = ROOT / "config/lib/02-ENGINEERING-TABLES/05-FASTENERS"


def iso4017_rows():
    # ISO 4017:2022, Figure 1 c,d. Intersect these limits with the marked
    # lengths in the engineering tables. Never fill gaps by interpolation.
    source = json.loads((TABLES / "fastener-source-tables.json").read_text(encoding="utf-8-sig"))
    result = {}
    for key, block in source.items():
        if not key.startswith("04-SCREWS/01-HEX-HEAD/03-FULL-AB/"):
            continue
        header, *rows = block["tables"][1]
        lengths = [int(row[0]) for row in rows]
        for column, name in enumerate(header[3:], 3):
            diameter = float(name.strip("()").removeprefix("M").replace(",", "."))
            # The table for the smallest sizes also contains 2 mm. The
            # nearest nominal length to 2 x 1.6 is 3 mm.
            shortest = 120 if diameter == 64 else min(lengths, key=lambda x: abs(x - 2*diameter))
            longest = min(10 * diameter, 200)
            result[diameter] = [mm for mm, row in zip(lengths, rows)
                                if shortest <= mm <= longest and row[column] == "+"]
    return result


def clearances():
    source = json.loads((TABLES / "fastener-source-tables.json").read_text(encoding="utf-8-sig"))
    result = {}
    for header, fine, medium, coarse, *_ in source["02-HOLES"]["tables"]:
        for column, name in enumerate(header[1:], 1):
            d = float(name.removeprefix("M").replace(",", "."))
            result[d] = [float(row[column].replace(",", ".")) for row in (fine, medium, coarse)]
    return result


def entries():
    lengths = iso4017_rows()
    holes = clearances()
    geometry = json.loads((TABLES / "hex-fastener-geometry.json").read_text(encoding="utf-8-sig"))
    parts = list(BASE.rglob("*.prtz"))
    for d, pitch, _, height, *_ in geometry["sizes"]:
        for prefix, role in (("HHS-ISO4017", "screw"), ("HN-ISO4032", "nut"), ("FW-ISO7089", "washer")):
            matches = []
            for part in parts:
                match = re.fullmatch(prefix + r"-M([0-9.]+)(?:x([0-9]+))?", part.stem)
                if match and float(match[1]) == d:
                    matches.append(part)
            if len(matches) != 1 or d not in lengths or not lengths[d]:
                raise ValueError(f"{prefix} M{d} missing or ambiguous")
            yield dict(file=matches[0].relative_to(BASE).as_posix(), role=role,
                       size=d, pitch=pitch, height=height,
                       clearance=holes.get(d, []) if role == "screw" else [],
                       lengths=lengths[d] if role == "screw" else [])


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    args.output.write_text(json.dumps(list(entries()), indent=2) + "\n", encoding="utf-8")

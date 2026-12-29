"""Verify the ISO 4014 Family rules against the reviewed engineering tables."""
import argparse
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
FOLDER = "04-SCREWS/01-HEX-HEAD/01-GRADE-AB"
BOLT = ROOT / "config/lib/02-ENGINEERING-TABLES/05-FASTENERS" / FOLDER / "HHB-ISO4014-generated.prtz"
LABELS = dict(cs="Délka", en="Length", de="Länge", fr="Longueur", ru="Длина", pl="Długość", it="Lunghezza")


def length_table():
    blocks = json.loads((ROOT / "tools/data/fastener-source-tables.json").read_text(encoding="utf-8-sig"))
    result = {}
    for key, block in blocks.items():
        if not key.startswith(FOLDER + "/"):
            continue
        header, *rows = block["tables"][1]
        for col, label in enumerate(header[3:], 3):
            diameter = float(label.strip("()").removeprefix("M").replace(",", "."))
            if diameter < 6:
                continue
            sizes = {}
            for row in rows:
                # A valid cell specifies both ls min and lg max. Ignore notes and gaps.
                cell = re.fullmatch(r"([\d,]+)\s*\|\s*([\d,]+)", row[col].strip())
                if not cell:
                    continue
                length = int(row[0])
                grip = float(cell[2].replace(",", "."))
                thread = 2*diameter + (6 if length <= 125 else 12 if length <= 200 else 25)
                if length - grip != thread or not 0 < float(cell[1].replace(",", ".")) < grip:
                    raise ValueError(f"Review M{diameter:g} x {length}")
                sizes[length] = int(thread)
            result[int(diameter)] = sizes
    return result


def verify(target):
    raw = target.read_bytes()
    text = raw.decode("utf-8")
    rows = json.loads(text.split("family_table=")[1].splitlines()[0])["instances"]
    table = length_table()
    rules = ["input(L, length)", "require(L >= 0)", "if L > 0", " d12 = L", "endif"]
    for row in rows:
        diameter, nominal, thread = (int(row["values"][key]) for key in ("d1", "d12", "d73"))
        sizes = table[diameter]
        requirement = "one_of(d12, " + ", ".join(map(str, sizes)) + ")"
        if row["name"] == "M33x170" and nominal not in sizes and thread == 78:
            # Previously supplied designation, outside the table. Preserve existing references.
            rules.extend(["# Retain the legacy M33x170 member.", "if d1 == 33",
                          " require(" + requirement.replace("d12, ", "d12, 170, ") + ")", "endif"])
        else:
            if sizes.get(nominal) != thread:
                raise ValueError("Unrecognised default " + row["name"])
            rules.extend([f"if d1 == {diameter}", f" require({requirement})", "endif"])
    rules.extend(["if d12 <= 125", " d73 = d1 * 2 + 6", "elseif d12 <= 200",
                  " d73 = d1 * 2 + 12", "else", " d73 = d1 * 2 + 25", "endif",
                  'standard = "ISO 4014"', 'stock = "M" & d1 & "x" & d12', "mass = model.mass", ""])
    source = json.loads(text.split("[Relations]")[1].splitlines()[1].removeprefix("Data="))
    if source != "\n".join(rules) or len({row["values"]["d1"] for row in rows}) != len(table):
        raise ValueError("Check the allowed lengths, diameter coverage and thread rules")
    for lang, label in LABELS.items():
        if f"L\\{lang}={label}" not in text.splitlines():
            raise ValueError("Missing length label for " + lang)
    print(f"{len(rows)} diameters, {sum(map(len, table.values()))} table sizes plus legacy M33x170")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("target", nargs="?", type=Path, default=BOLT)
    verify(parser.parse_args().target)

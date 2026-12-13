"""Keep the native spline catalogue aligned with the engineering tables."""
import argparse
import json
import math
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "tools/data/shaft-tables.json"
TARGET = ROOT / "resources/data/mech/splines.json"


def catalogue():
    source = json.loads(SOURCE.read_text(encoding="utf-8"))
    pages = {page["path"]: page for page in source["pages"]}
    result = {"schema": 1, "source": "tools/data/shaft-tables.json", "catalogues": []}
    for series, directory, standard in (
        ("light", "01-LIGHT", "ISO 14"),
        ("medium", "02-MEDIUM", "ISO 14"),
        ("heavy", "03-HEAVY", "DIN 5464"),
    ):
        rows = []
        for source_row in pages[f"04-STRAIGHT/{directory}"]["rows"]:
            z, d, major, width = (float(value.replace(",", ".")) for value in source_row[:4])
            row = {"id": f"{z:g}x{d:g}x{major:g}x{width:g}", "teeth": int(z),
                   "minor_diameter": d, "major_diameter": major, "tooth_width": width,
                   "root_radius_max": float(source_row[8].replace(",", ".")),
                   "relief_diameter_min": float(source_row[4].replace(",", "."))}
            assert z == int(z) and 3 <= z <= 100 and 0 < width < d < major
            assert 0 <= row["root_radius_max"] < width / 2
            assert 0 < row["relief_diameter_min"] <= d
            rows.append(row)
        assert len({row["id"] for row in rows}) == len(rows)
        result["catalogues"].append({"id": series, "standard": standard, "rows": rows})
    for series, directory in (("fine", "01-STRAIGHT"), ("fine-involute", "02-INVOLUTE")):
        rows = []
        for record in pages[f"03-FINE/{directory}"]["rows"]:
            values = [float(v.replace(",", ".")) for v in record[:-1]]
            nominal, z, diameter = values[:3]
            if series == "fine":
                major, minor, r1, bore, root, r2 = values[3:]
                shift, beta = 0, 60
            else:
                shift, major, minor, bore, root, contact = values[3:]
                assert diameter == 1.5 * z
                alpha = math.radians(27.5)
                angle = math.radians(int(record[-1].removesuffix("°"))) / 2
                width = math.pi * .75 + 2 * shift * math.tan(alpha)
                roll = angle - math.pi / z + width / diameter + math.tan(alpha) - alpha
                assert abs(diameter * math.cos(alpha) * math.hypot(1, roll) - contact) < .001
                r1 = r2 = 0.7
                beta = int(record[-1].removesuffix("°"))
            rows.append(dict(id=f"{nominal:g}x{z:g}", teeth=int(z), diameter=diameter,
                             major_diameter=major, minor_diameter=minor, hub_minor=bore, hub_major=root,
                             root_radius_max=r1, hub_root=r2, shift=shift, beta_degrees=beta))
        result["catalogues"].append(dict(id=series, standard="ČSN 01 4933", rows=rows))

    page = pages["05-INVOLUTE"]
    modules = [float(re.search(r"m=\(?([\d,]+)", col)[1].replace(",", ".")) for col in page["headers"][1:]]
    rows = []
    for record in page["rows"]:
        nominal = int(record[0].strip("()"))
        for module, value in zip(modules, record[1:], strict=True):
            if value == "-":
                continue
            z = int(value)
            pitch = module * z
            thickness = math.pi * module / 2 + (nominal - pitch - 1.1 * module) * math.tan(math.pi / 6)
            assert 0 < thickness < math.pi * module
            assert pitch * math.cos(math.pi / 6) < nominal - 2 * module
            rows.append(dict(id=f"{nominal}x{module:g}x{z}", teeth=z, diameter=nominal, module=module))
    result["catalogues"].append(dict(id="involute", standard="ČSN 01 4952", rows=rows))
    return json.dumps(result, ensure_ascii=False, indent=2) + "\n"


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    text = catalogue()
    if args.check:
        if not TARGET.is_file() or TARGET.read_text(encoding="utf-8") != text:
            raise SystemExit("Spline catalogue is not synchronized with the engineering tables")
    else:
        TARGET.write_text(text, encoding="utf-8")
    for group in json.loads(text)["catalogues"]:
        print(group["id"], len(group["rows"]), "nominal table rows verified")

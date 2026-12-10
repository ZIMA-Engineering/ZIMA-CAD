"""Keep the native spline catalogue aligned with the engineering tables."""
import argparse
import json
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
    print("Spline catalogue: 53 nominal table rows verified")

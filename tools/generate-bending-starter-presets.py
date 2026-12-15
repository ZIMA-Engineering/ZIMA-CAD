"""Reproduce editable starter estimates; no manufacturer calibration is implied.

Source: Wilson Tool B332F (March 2019), metric V-opening guidelines, page 1.
https://wilsontool.com/en-us/resources/air-bending-force-chart
The thickness-dependent ratios are guidelines, not a compatible-tool matrix.
Take the first two listed metric openings at or above the guideline. Do not
interpolate its uncovered thickness bands. K and Ri are user-requested workshop
defaults, independent of the source's approximate bending forces and radii.
"""
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
DEST = ROOT / "config/lib/01-ZIMA-CAD/01-SHEETMETAL/02-BENDING/starter-presets.json"
THICKNESSES = [.3, .5, .8, 1, 1.2, 1.5, 2, 2.5, 3, 4, 5, 6, 8, 10, 12, 15]
OPENINGS = [4, 6, 7, 8, 10, 12, 14, 16, 18, 20, 25, 32, 40, 50, 63, 80, 100, 125, 160, 200, 250]
K = {"steel": .44, "stainless": .25, "aluminum": .6}


def opening_ratio(thickness):
    if thickness <= 2.6:
        return 6
    if 3 <= thickness <= 8:
        return 8
    if 9 <= thickness <= 12:
        return 10
    if thickness >= 14:
        return 12
    raise ValueError("No source guideline for this thickness")


def main():
    # Read committed factory group labels, never a developer's personal table.
    factory = json.loads(subprocess.check_output(
        ["git", "show", "HEAD:config/lib/01-ZIMA-CAD/01-SHEETMETAL/02-BENDING/bending-tools.json"], cwd=ROOT))
    groups = [g for g in factory["groups"] if g["id"] in K]
    tools = []
    for group in groups:
        group["thicknesses"] = THICKNESSES
        for thickness in THICKNESSES:
            openings = [v for v in OPENINGS if v >= thickness * opening_ratio(thickness)][:2]
            assert len(openings) == 2
            for opening in openings:
                tools.append(dict(
                    id=f"zc-starter-v1:{group['id']}:t{thickness:g}:v{opening}",
                    group_id=group["id"], group_name=group["name"],
                    name=f"V{opening}", manufacturer="", punch="",
                    note="https://wilsontool.com/en-us/resources/air-bending-force-chart",
                    thickness_mm=thickness, opening_mm=opening,
                    inside_radius_mm=thickness, k_factor=K[group["id"]],
                    minimum_angle=90, maximum_angle=90, preferred=False,
                    allowance_method="k_factor", deduction90_mm=0))
    data = dict(format="zima-bending-catalogue", version=2, groups=groups, tools=tools)
    DEST.write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(f"Wrote {len(tools)} starter estimates in {len(groups)} groups")


if __name__ == "__main__":
    main()

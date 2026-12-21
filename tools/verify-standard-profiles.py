"""Reject obsolete ordinary profile commands in shipped Parts and example archives."""

import json
from pathlib import Path
import subprocess
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
PARTS = {".prtz", ".symz", ".tblz", ".frmz", ".toolz"}


def check_history(stream, source):
    problems = []
    for line in stream:
        if not line.startswith(b"param.cpp_history="):
            continue
        row = json.loads(line.partition(b"=")[2])
        kind = row.get("type")
        if ((kind == "extrusion" and not row.get("sheet_cut")) or
                (kind == "revolution" and not row.get("sheet_metal"))):
            problems.append(f"{source}  {row['id']}  {kind}")
    return problems


def main():
    tracked = subprocess.check_output(
        ["git", "ls-files", "-z", "--", "config", "examples", "www/0300-documentation"], cwd=ROOT
    )
    problems = []
    count = 0
    for name in tracked.decode("utf-8").split("\0"):
        path = ROOT / name
        if path.suffix.lower() in PARTS:
            with path.open("rb") as stream:
                problems.extend(check_history(stream, name))
            count += 1
        elif path.suffix.lower() == ".zip" and "work-examples" in path.parts:
            with ZipFile(path) as archive:
                for entry in archive.infolist():
                    if Path(entry.filename).suffix.lower() in PARTS:
                        with archive.open(entry) as stream:
                            problems.extend(check_history(stream, f"{name}/{entry.filename}"))
                        count += 1
    if not count:
        raise SystemExit("No native factory documents found")
    if problems:
        raise SystemExit("Use the unified Feature command for ordinary profiles\n" + "\n".join(problems))
    print(f"Checked {count} native factory documents including example ZIP members")


if __name__ == "__main__":
    main()

"""Rehearse a manufacturer import and update in a disposable local library."""

import argparse
import hashlib
from pathlib import Path
import shutil
import stat
import tempfile


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def inventory(root):
    """Use paths relative to one supplier, independent of the receiving category."""
    if not root.is_dir():
        raise ValueError(f"Expected a supplier directory: {root}")
    files = {}
    seen = set()
    pending = [root]
    while pending:
        path = pending.pop()
        info = path.lstat()
        if stat.S_ISLNK(info.st_mode) or getattr(info, "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT:
            raise ValueError(f"Linked entry in source: {path}")
        name = path.relative_to(root).as_posix()
        if name.casefold() in seen or "\\" in name:
            raise ValueError(f"Ambiguous source path: {name}")
        seen.add(name.casefold())
        if stat.S_ISREG(info.st_mode):
            files[name] = digest(path)
        elif stat.S_ISDIR(info.st_mode):
            pending.extend(sorted(path.iterdir(), reverse=True))
        else:
            raise ValueError(f"Unexpected source entry: {name}")
    if not files:
        raise ValueError(f"Empty source: {root}")
    return files


def pull(source, target, previous, current):
    # Only called with inventories generated here and a private temporary target.
    # Check every conflict before copying anything. Keep files absent upstream.
    changes = []
    for name, expected in current.items():
        dest = target / name
        present = digest(dest) if dest.is_file() else None
        if present == expected:
            continue
        if present != previous.get(name):
            raise FileExistsError(name)
        if digest(source / name) != expected:
            raise ValueError(f"Source changed during verification: {name}")
        changes.append(name)
    for name in changes:
        dest = target / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(source / name, dest)
        if digest(dest) != current[name]:
            raise ValueError(f"Copy mismatch: {name}")
    return len(changes)


def rehearse(work, source, update):
    if any(work.resolve().is_relative_to(p.resolve()) for p in (source, update) if p is not None):
        raise ValueError("The temporary workspace must be outside the source")
    target = work / "library" / "08-BEARINGS" / "Example"
    first = inventory(source)
    count = pull(source, target, {}, first)
    if inventory(target) != first or pull(source, target, first, first):
        raise RuntimeError("Initial import or unchanged refresh failed")
    # Exercise a separate author copy even when only one revision is available.
    if update is None:
        update = work / "revision"
        shutil.copytree(target, update)
        with (update / next(iter(first))).open("ab") as stream:
            stream.write(b"test revision")
    current = inventory(update)
    changed = [name for name in current if first.get(name) != current[name]]
    if changed:
        name = changed[-1]
        path = target / name
        path.parent.mkdir(parents=True, exist_ok=True)
        edit = b"local edit"
        while hashlib.sha256(edit).hexdigest() in (first.get(name), current[name]):
            edit += b"!"
        path.write_bytes(edit)
        before = inventory(target)
        try:
            pull(update, target, first, current)
        except FileExistsError as error:
            if error.args[0] != name or inventory(target) != before:
                raise RuntimeError("Conflict changed the local copy") from error
        else:
            raise RuntimeError("Local edit was overwritten")
        if name in first:
            shutil.copyfile(source / name, path)
        else:
            path.unlink()
    updates = pull(update, target, first, current)
    if inventory(target) != {**first, **current} or updates != len(changed):
        raise RuntimeError("Update changed unrelated files")
    print(f"Files imported: {count}. Repeated import wrote 0. Updates: {updates}.")
    if changed:
        print("Conflicting local edit preserved. No files written on conflict.")
    if inventory(source) != first:
        raise RuntimeError("Author source changed during verification")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", nargs="?", type=Path, help="Local author directory for one supplier")
    parser.add_argument("update", nargs="?", type=Path, help="Optional second revision of that directory")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="zc-manufacturer-") as directory:
        work = Path(directory)
        if args.source is None:
            args.source = work / "author"
            args.source.mkdir()
            (args.source / "sample.txt").write_text("revision 1", encoding="utf-8")
        rehearse(work, args.source, args.update)

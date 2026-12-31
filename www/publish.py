"""Publish only the generated, checked zima-cad.org website over pinned SFTP."""
import argparse
import base64
import getpass
import hashlib
import io
import json
import os
from pathlib import Path, PurePosixPath
import stat
import sys
import tempfile
import uuid

WEB = Path(__file__).resolve().parent
HOST = "zima-cad.org"
HOST_KEY = "kQoefbtkFKpjpZxniI2NK0OZqZ4mZIfhmjr9PrbxpMI"
PRIVATE = Path.home() / ".config" / "zima-cad" / HOST
ACCOUNT = PRIVATE / ("account.dpapi" if os.name == "nt" else "account.json")
CACHE = PRIVATE / "published.json"


def protect(data, encrypt):
    if os.name != "nt":
        return data
    import ctypes as c

    class Blob(c.Structure):
        _fields_ = [("length", c.c_uint32), ("ptr", c.c_void_p)]

    buffer = c.create_string_buffer(data)
    original, result = Blob(len(data), c.addressof(buffer)), Blob()
    api = c.windll.crypt32
    fn = api.CryptProtectData if encrypt else api.CryptUnprotectData
    if not fn(c.byref(original), None, None, None, None, 1, c.byref(result)):
        raise c.WinError()
    try:
        return c.string_at(result.ptr, result.length)
    finally:
        c.windll.kernel32.LocalFree(c.c_void_p(result.ptr))


def save_private(path, data):
    path.parent.mkdir(parents=True, mode=0o700, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as f:
        f.write(data)
    try:
        os.replace(f.name, path)
    finally:
        Path(f.name).unlink(missing_ok=True)


def credentials():
    if not ACCOUNT.is_file():
        raise ValueError("Run the launcher with --configure in a terminal first.")
    if ACCOUNT.is_symlink() or (os.name != "nt" and ACCOUNT.stat().st_mode & 0o077):
        raise ValueError("Use a private account file with permissions 0600.")
    return json.loads(protect(ACCOUNT.read_bytes(), False))


def configure():
    if not sys.stdin.isatty():
        raise ValueError("Configuration requires an interactive terminal.")
    user = getpass.getpass("SFTP user: ").strip()
    password = getpass.getpass("SFTP password: ")
    if not user or not password:
        raise ValueError("Empty account details.")
    save_private(ACCOUNT, protect(json.dumps([user, password]).encode(), True))
    if credentials() != [user, password]:
        raise ValueError("Cannot verify saved account.")
    print("Local configuration verified. No connection made.")


def select_outputs(manifest, folder):
    scope = folder.resolve(strict=True).relative_to(WEB)
    selected = {}
    for name, digest in manifest.items():
        path = PurePosixPath(name)
        if (path.is_absolute() or path.as_posix() != name or "\\" in name or ":" in name or
                ".." in path.parts or "scripts" in path.parts or "_source" in path.parts or
                any(p.startswith(".") for p in path.parts) or
                name not in {"favicon.ico",
                             "0300-documentation/work-examples/05-SPHERICAL-4R/0000-index/Spherical-4R.zip",
                             "0300-documentation/work-examples/06-VALVE-TRAIN/0000-index/Valve-Train.zip",
                             "0300-documentation/work-examples/08-WANKEL/0000-index/Wankel.zip",
                             "0300-documentation/work-examples/09-WANKEL-GEARED/0000-index/Wankel-Geared.zip",
                             "0300-documentation/work-examples/10-CFD/0000-index/NACA-0012-8m.zip"}
                and path.suffix not in {".asmz", ".css", ".html", ".ini", ".js", ".mp4", ".png",
                                    ".prtz", ".svg", ".txt", ".xml", ".jpg", ".jpeg", ".webp"}):
            raise ValueError("Unexpected public path: " + name)
        file = WEB / name
        if file.resolve(strict=True) != file or not file.is_file():
            raise ValueError("Invalid public file: " + name)
        if file.is_relative_to(WEB / scope):
            selected[name] = digest
    if not selected:
        raise ValueError("No public files in selected folder.")
    return selected


def remote_hash(sftp, name, size, backup=None):
    digest = hashlib.sha256()
    with sftp.open(name, "rb") as stream:
        stream.prefetch(size, max_concurrent_requests=32)
        while chunk := stream.read(256 * 1024):
            digest.update(chunk)
            if backup is not None:
                backup.write(chunk)
    return digest.hexdigest()


def replace(sftp, name, data, digest, previous):
    # Upload next to the destination so publication never exposes a partial file.
    temp = name + "." + uuid.uuid4().hex + ".tmp"
    try:
        sftp.putfo(io.BytesIO(data), temp, file_size=len(data), confirm=True)
        if remote_hash(sftp, temp, len(data)) != digest:
            raise ValueError("Upload verification failed: " + name)
        if previous is None:
            sftp.rename(temp, name)
        else:
            current = sftp.lstat(name)
            if (not stat.S_ISREG(current.st_mode) or current.st_size != previous.st_size or
                    current.st_mtime != previous.st_mtime):
                raise ValueError("Remote file changed: " + name)
            try:
                sftp.posix_rename(temp, name)
            except OSError as error:
                if "unsupported" not in str(error).lower() and "not supported" not in str(error).lower():
                    raise
                old = temp + ".old"
                sftp.rename(name, old)
                try:
                    sftp.rename(temp, name)
                except Exception:
                    sftp.rename(old, name)
                    raise
                sftp.remove(old)
    finally:
        try:
            sftp.remove(temp)
        except FileNotFoundError:
            pass


def sync(sftp, files):
    anchor = sftp.lstat("index.html")
    if not stat.S_ISREG(anchor.st_mode) or anchor.st_size > 1024 * 1024:
        raise ValueError("Unexpected site root.")
    with sftp.open("index.html", "rb") as f:
        index = f.read()
    if b"ZIMA-CAD" not in index or b"0000-index/" not in index:
        raise ValueError("Wrong SFTP root.")
    cache = json.loads(CACHE.read_bytes()) if CACHE.exists() else {}
    backup = PRIVATE / "backups" / uuid.uuid4().hex
    listings = {}

    def listing(folder):
        if folder not in listings:
            if folder != ".":
                parent = PurePosixPath(folder)
                siblings = listing(str(parent.parent))
                attr = siblings.get(parent.name)
                if attr is None:
                    sftp.mkdir(folder)
                elif not stat.S_ISDIR(attr.st_mode):
                    raise ValueError("Invalid remote directory: " + folder)
            listings[folder] = {entry.filename: entry for entry in sftp.listdir_attr(folder)}
        return listings[folder]

    changed = 0
    # Publish pages after their media and entry points last.
    for name in sorted(files, key=lambda n: (n == "index.html", n.endswith(".html"), -n.count("/"), n)):
        path = PurePosixPath(name)
        entry = listing(str(path.parent)).get(path.name)
        digest = files[name]
        data = (WEB / name).read_bytes()
        if hashlib.sha256(data).hexdigest() != digest:
            raise ValueError("Local file changed: " + name)
        if entry is not None:
            if not stat.S_ISREG(entry.st_mode):
                raise ValueError("Invalid remote file: " + name)
            stamp = [digest, entry.st_size, entry.st_mtime]
            if cache.get(name) == stamp and len(data) == entry.st_size:
                continue
            with tempfile.TemporaryFile() as f:
                old_digest = remote_hash(sftp, name, entry.st_size, f)
                if old_digest == digest:
                    cache[name] = stamp
                    continue
                f.seek(0)
                save_private(backup / name, f.read())
        replace(sftp, name, data, digest, entry)
        remote = sftp.lstat(name)
        cache[name] = [digest, remote.st_size, remote.st_mtime]
        changed += 1
        print("Uploaded", name, flush=True)
    save_private(CACHE, json.dumps(cache).encode())
    print(f"Uploaded {changed}, unchanged {len(files) - changed}.")
    return changed


def publish(files):
    import paramiko

    class SiteKey(paramiko.MissingHostKeyPolicy):
        def missing_host_key(self, client, hostname, key):
            fingerprint = base64.b64encode(hashlib.sha256(key.asbytes()).digest()).decode().rstrip("=")
            if hostname != HOST or fingerprint != HOST_KEY:
                raise ValueError("Unexpected SFTP server key.")

    user, password = credentials()
    with paramiko.SSHClient() as client:
        client.set_missing_host_key_policy(SiteKey())
        client.connect(HOST, port=22, username=user, password=password, look_for_keys=False,
                       allow_agent=False, timeout=15, auth_timeout=15, banner_timeout=15)
        client.get_transport().set_keepalive(20)
        with client.open_sftp() as sftp:
            sftp.get_channel().settimeout(90)
            sync(sftp, files)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--configure", action="store_true")
    mode.add_argument("--dry-run", action="store_true")
    args = parser.parse_args()
    if args.configure:
        configure()
        return
    if not __debug__:
        raise ValueError("Python checks must be enabled.")
    # Local dependencies also used by the desktop development build.
    for folder in ("www-tools", "deploy-tools"):
        sys.path.insert(0, str(WEB.parent / "build" / folder))
    sys.path.insert(0, str(WEB))
    import check
    folder = Path(os.environ.get("ZCP_DIRECTORY") or WEB)
    folder.resolve(strict=True).relative_to(WEB)
    if not args.dry_run:
        from build import build
        build()
    check.main()
    files = select_outputs(json.loads((WEB / "_source/outputs.json").read_bytes()), folder)
    print(f"{len(files)} public files selected for {HOST}.", flush=True)
    if not args.dry_run:
        publish(files)


if __name__ == "__main__":
    try:
        main()
    except Exception as exc:
        # Never log connection details or values from private configuration.
        print(str(exc) if isinstance(exc, (ValueError, ModuleNotFoundError)) and
              not isinstance(exc, json.JSONDecodeError) else type(exc).__name__, file=sys.stderr)
        sys.exit(1)

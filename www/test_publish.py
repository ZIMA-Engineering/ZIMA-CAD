"""Offline contract tests for the website publisher. No network or user credentials."""
import hashlib
from pathlib import Path
import stat
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import publish


class LocalServer:
    def __init__(self, base):
        self.base = base
        self.writes = []
        self.fail_activation = False
        (base / "index.html").write_bytes(b"ZIMA-CAD 0000-index/")
        (base / "extra.txt").write_bytes(b"remote only")

    def open(self, name, mode):
        stream = (self.base / name).open(mode)
        stream.prefetch = lambda *a, **k: None
        return stream

    def lstat(self, name):
        return (self.base / name).lstat()

    def listdir_attr(self, folder):
        return [SimpleNamespace(filename=p.name, st_mode=p.lstat().st_mode, st_size=p.stat().st_size,
                                st_mtime=p.stat().st_mtime) for p in (self.base / folder).iterdir()]

    def mkdir(self, folder):
        (self.base / folder).mkdir()

    def putfo(self, f, name, **options):
        self.writes.append(name)
        (self.base / name).write_bytes(f.read())

    def rename(self, source, dest):
        if self.fail_activation and source.endswith(".tmp"):
            raise OSError("Activation failed")
        (self.base / source).rename(self.base / dest)

    def posix_rename(self, source, dest):
        raise OSError("Operation not supported")

    def remove(self, name):
        (self.base / name).unlink()


class PublisherTest(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        base = Path(tmp.name).resolve()
        self.web = base / "site"
        self.remote = base / "server"
        self.remote.mkdir()
        (self.web / "pages").mkdir(parents=True)
        self.server = LocalServer(self.remote)
        override = patch.multiple(publish, WEB=self.web, PRIVATE=base / "private", CACHE=base / "cache")
        override.start()
        self.addCleanup(override.stop)
        self.page = self.web / "pages/info.html"
        self.page.write_bytes(b"one")

    def files(self):
        return publish.select_outputs({"pages/info.html": hashlib.sha256(self.page.read_bytes()).hexdigest()},
                                      self.web / "pages")

    def test_one_way_update(self):
        self.assertEqual(publish.sync(self.server, self.files()), 1)
        self.assertEqual(publish.sync(self.server, self.files()), 0)
        self.page.write_bytes(b"two")
        self.assertEqual(publish.sync(self.server, self.files()), 1)
        self.assertEqual((self.remote / "pages/info.html").read_bytes(), b"two")
        self.assertEqual((self.remote / "extra.txt").read_bytes(), b"remote only")
        self.assertEqual(len(self.server.writes), 2)
        self.assertEqual(next(publish.PRIVATE.rglob("info.html")).read_bytes(), b"one")
        self.server.fail_activation = True
        self.page.write_bytes(b"three")
        with self.assertRaises(OSError):
            publish.sync(self.server, self.files())
        self.assertEqual((self.remote / "pages/info.html").read_bytes(), b"two")

    def test_native_example_downloads(self):
        for folder, name in (("05-SPHERICAL-4R", "Spherical-4R"), ("06-VALVE-TRAIN", "Valve-Train"),
                             ("08-WANKEL", "Wankel"), ("09-WANKEL-GEARED", "Wankel-Geared"),
                             ("10-CFD", "NACA-0012-8m")):
            with self.subTest(folder=folder):
                self.check_example_archive(f"0300-documentation/work-examples/{folder}/0000-index/{name}.zip")

    def check_example_archive(self, path):
        archive = self.web / path
        archive.parent.mkdir(parents=True)
        archive.write_bytes(b"example")
        manifest = {path: hashlib.sha256(archive.read_bytes()).hexdigest()}
        self.assertEqual(publish.select_outputs(manifest, archive.parent), manifest)
        other = archive.with_name("private.zip")
        other.write_bytes(b"other")
        with self.assertRaises(ValueError):
            publish.select_outputs({other.relative_to(self.web).as_posix(): ""}, self.web)

    def test_scope_and_integrity(self):
        for bad in ["../other", "_source/data.json", "0000-index/scripts/notes.html",
                    "account.dpapi", "publish.py", "other.bat", "/index.html"]:
            with self.assertRaises(ValueError):
                publish.select_outputs({bad: ""}, self.web)
        with self.assertRaises(ValueError):
            publish.select_outputs({}, self.web.parent)
        before = self.files()
        self.page.write_bytes(b"changed")
        with self.assertRaises(ValueError):
            publish.sync(self.server, before)
        (self.remote / "index.html").write_bytes(b"another site")
        with self.assertRaises(ValueError):
            publish.sync(self.server, self.files())
        self.assertEqual(self.server.writes, [])

    def test_remote_link(self):
        fake = SimpleNamespace(filename="pages", st_mode=stat.S_IFLNK)
        self.server.listdir_attr = lambda folder: [fake]
        with self.assertRaises(ValueError):
            publish.sync(self.server, self.files())
        self.assertEqual(self.server.writes, [])


if __name__ == "__main__":
    unittest.main()

#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build and install an optional, local whisper.cpp CLI and multilingual model."""

import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
from urllib.request import urlopen


TAG = "v1.9.6"
REVISION = "96ec4d9823e9d0211944172da35f9f29134af990"
MODEL = "ggml-large-v3-turbo-q5_0.bin"
MODEL_URL = ("https://huggingface.co/ggerganov/whisper.cpp/resolve/"
             "5359861c739e955e79d9a303bcbc70fb988958b1/" + MODEL)
MODEL_SHA256 = "394221709cd5ad1f40c46e6031ca61bce88931e6e088c188294c6d5a55ffa7e2"
LICENSE_URL = ("https://raw.githubusercontent.com/openai/whisper/"
               "86098128c0b4f24f0e2aa2994de830614b474227/LICENSE")
LICENSE_SHA256 = "b5d65a59060e68c4ff940e1eddfa6f94b2d68fdf58ed7f4dd57721c997e35e9d"


def default_directory():
    if os.name == "nt":
        base = Path(os.environ["LOCALAPPDATA"])
    else:
        base = Path(os.getenv("XDG_DATA_HOME") or Path.home() / ".local/share")
    return base / "ZIMA-CAD/ai/speech"


def fetch(url, path, expected):
    digest = hashlib.sha256()
    with urlopen(url, timeout=90) as response, path.open("xb") as target:
        for chunk in iter(lambda: response.read(1024 * 1024), b""):
            digest.update(chunk)
            target.write(chunk)
    if digest.hexdigest() != expected:
        raise ValueError(f"SHA-256 mismatch for {path.name}")


def install(destination):
    if destination.exists() or destination.is_symlink():
        raise FileExistsError(f"Choose a new directory. Existing files are preserved in {destination}")
    destination.parent.mkdir(exist_ok=True, parents=True)
    name = "whisper-cli.exe" if os.name == "nt" else "whisper-cli"
    with tempfile.TemporaryDirectory(dir=destination.parent) as temp:
        source, build, files = (Path(temp) / p for p in ("src", "build", "files"))
        subprocess.run(["git", "clone", "--depth", "1", "--branch", TAG,
                        "https://github.com/ggml-org/whisper.cpp.git", source], check=True)
        commit = subprocess.check_output(["git", "-C", source, "rev-parse", "HEAD"], text=True)
        if commit.strip() != REVISION:
            raise ValueError("Unexpected whisper.cpp source revision")
        subprocess.run(["cmake", "-S", source, "-B", build, "-G", "Ninja",
                        "-DCMAKE_BUILD_TYPE=Release", "-DBUILD_SHARED_LIBS=OFF",
                        "-DWHISPER_BUILD_TESTS=OFF", "-DGGML_NATIVE=OFF",
                        "-DGGML_OPENMP=OFF", "-DWHISPER_SDL2=OFF"], check=True)
        subprocess.run(["cmake", "--build", build, "--target", "whisper-cli", "--parallel", "4"],
                       check=True)
        files.mkdir()
        shutil.copy2(build / "bin" / name, files / name)
        shutil.copy2(source / "LICENSE", files / "whisper.cpp-LICENSE.txt")
        fetch(MODEL_URL, files / MODEL, MODEL_SHA256)
        fetch(LICENSE_URL, files / "whisper-model-LICENSE.txt", LICENSE_SHA256)
        with (source / "samples/jfk.wav").open("rb") as audio:
            transcript = subprocess.check_output(
                [files / name, "-m", files / MODEL, "-l", "en", "-np", "-nt",
                 "-otxt", "-of", "-", "-f", "-"], stdin=audio, cwd=files, timeout=180)
        if b"country" not in transcript.lower():
            raise ValueError("The offline speech test failed")
        files.rename(destination)
    print(f"Local speech recognition is ready in {destination}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--destination", type=Path, default=default_directory())
    install(parser.parse_args().destination.absolute())

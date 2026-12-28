"""Optionally compress large runtime members outside the signing process.

Run with deflate 0.9.0. The output is disposable and contains no signing data.
The publisher verifies each selected block against the accepted file itself.
"""
import argparse
import hashlib
from pathlib import Path
import zipfile
import zlib

import deflate


def prepare(archive, cache):
    cache.mkdir(parents=True, exist_ok=True)
    total = 0
    with zipfile.ZipFile(archive) as source:
        for entry in source.infolist():
            if not entry.filename.lower().endswith(('.dll', '.exe', '.pak')):
                continue
            if not 1024**2 <= entry.file_size <= 512 * 1024**2:
                continue
            data = source.read(entry)
            output = cache / (hashlib.sha256(data).hexdigest() + '.deflate')
            if output.is_file() and output.stat().st_size >= len(data):
                raise ValueError('Invalid DEFLATE block size for ' + entry.filename)
            block = output.read_bytes() if output.is_file() else deflate.deflate_compress(data, 10)
            decoder = zlib.decompressobj(-15)
            if (decoder.decompress(block, len(data) + 1) != data or not decoder.eof
                    or decoder.unused_data or decoder.unconsumed_tail):
                raise ValueError('Invalid DEFLATE block for ' + entry.filename)
            saving = len(zlib.compress(data, 9)) - 6 - len(block)
            if saving > 0:
                if not output.exists():
                    output.write_bytes(block)
                total += saving
                print(entry.filename, saving, flush=True)
    print('Bytes saved against default compression', total)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archive', type=Path)
    parser.add_argument('cache', type=Path)
    options = parser.parse_args()
    prepare(options.archive, options.cache)

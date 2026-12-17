"""Sign or verify the public, data-only manufacturer catalogue.

The reviewed sources are explicit allowlists. Never walk the local library,
read the private manifest or include project files in the download.
"""
import argparse
import base64
import hashlib
import json
from pathlib import Path
import re
import runpy
from urllib.parse import urlsplit, parse_qsl
import uuid

from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'catalogues/manufacturers.json'
DOMAIN = b'ZIMA-CAD manufacturer catalogue v1\n'
LANGS = ('cs', 'en', 'de', 'fr', 'ru', 'pl', 'it')


def read(path):
    return json.loads(path.read_text(encoding='utf-8'))


def catalogue():
    data = ROOT / 'tools/data'
    folders = read(data / 'manufacturer-library.json')
    suppliers = read(data / 'manufacturer-suppliers.json')
    seen = {'': ''}
    entries = []
    for row in folders + suppliers:
        path = row['directory']
        if not path:
            continue
        parent, _, name = path.rpartition('/')
        if not re.fullmatch('[A-Za-z0-9_-]{1,100}', name) or parent not in seen or path in seen:
            raise ValueError(f'Invalid directory {path}')
        if bool(parent) != (row in suppliers) or '/' in parent:
            raise ValueError(f'Unexpected directory level {path}')
        labels = row.get('labels') or dict.fromkeys(LANGS, row['name'])
        if set(labels) != set(LANGS) or any(not v.strip() or not v.isprintable() for v in labels.values()):
            raise ValueError(f'Invalid name {path}')
        # Match the original reviewed IDs. Physical library moves must not change this namespace.
        identifier = str(uuid.uuid5(uuid.NAMESPACE_URL, 'config/lib/04-MANUFACTURERS/' + path))
        seen[path] = identifier
        record = dict(id=identifier, parent=seen[parent], directory=name, labels=labels)
        if 'website' in row:
            url = urlsplit(row['website'])
            if (url.scheme != 'https' or not url.hostname or url.username is not None or url.fragment
                    or any(k not in ('tab', 'language', 'country') for k, _ in parse_qsl(url.query, keep_blank_values=True))):
                raise ValueError(f'Unexpected website {path}')
            record['url'] = row['website']
        # Only category artwork already tracked in the public starter set is approved.
        if not parent and 'logo' in row:
            logo = ROOT / 'config/lib/03-MANUFACTURERS' / name / '0000-index/logo-text.png'
            png = logo.read_bytes()
            if hashlib.sha256(png).hexdigest() != row['logo']['sha256'] or not png.startswith(b'\x89PNG\r\n\x1a\n'):
                raise ValueError(f'Unexpected artwork {path}')
            record['png'] = base64.b64encode(png).decode('ascii')
        # Older clients accept only PNG artwork. Keep their signed descriptor
        # separate so they can still install the original redirect pages.
        for field in ('package', 'fullPackage'):
            if field not in row:
                continue
            package = row[field]
            if (not parent or set(package) != {'tag', 'asset', 'sha256', 'size', 'parts'}
                    or not re.fullmatch(r'catalogue-[A-Za-z0-9_-]+', package['tag'])
                    or not re.fullmatch(r'[A-Za-z0-9_-]+\.zip', package['asset'])
                    or not re.fullmatch('[a-f0-9]{64}', package['sha256'])
                    or not 0 < package['size'] <= 256 * 1024**2
                    or not 0 < package['parts'] <= 10000):
                raise ValueError(f'Invalid manufacturer package {path}')
            record[field] = package
        if 'fullPackage' in row and row['fullPackage']['parts'] != row.get('package', {}).get('parts'):
            raise ValueError(f'Inconsistent manufacturer packages {path}')
        entries.append(record)
    return ('[\n' + ',\n'.join(json.dumps(e, ensure_ascii=False, sort_keys=True,
                                          separators=(',', ':')) for e in entries) + '\n]').encode()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--check', action='store_true')
    mode.add_argument('--private', type=Path)
    args = parser.parse_args()
    trusted = read(ROOT / 'cpp/update/trusted-keys.json')
    body = catalogue()
    if args.private:
        signing = runpy.run_path(str(ROOT / 'tools/distribution/update-release.py'))
        key = signing['load_key'](args.private)
        public = key.public_key().public_bytes_raw().hex()
        key_id = next(k for k, value in trusted.items() if value == public)
        header = json.dumps(dict(key=key_id, signature=key.sign(DOMAIN + body).hex()))
        OUT.parent.mkdir(exist_ok=True)
        OUT.write_bytes(header[:-1].encode() + b',\n"entries":' + body + b'}\n')
    raw = OUT.read_bytes().replace(b'\r\n', b'\n')
    envelope = json.loads(raw)
    if not raw.endswith(b',\n"entries":' + body + b'}\n') or len(raw) > 2**21:
        raise ValueError('Rebuild the signed catalogue from the reviewed entries')
    Ed25519PublicKey.from_public_bytes(bytes.fromhex(trusted[envelope['key']])).verify(
        bytes.fromhex(envelope['signature']), DOMAIN + body)
    print(f"Verified {len(envelope['entries'])} signed folders, {len(raw)} bytes")


if __name__ == '__main__':
    main()

"""Install checksum-pinned backup helpers alongside the CAD executable."""
import bz2
import hashlib
import io
from pathlib import Path
import urllib.request
import zipfile


def install(binary, licenses, cache, *, windows):
    binary, licenses, cache = map(Path, (binary, licenses, cache))
    for folder in (binary, licenses, cache):
        folder.mkdir(parents=True, exist_ok=True)

    def verified(url, name, digest):
        path = cache / name
        if path.is_file():
            data = path.read_bytes()
        else:
            with urllib.request.urlopen(url, timeout=120) as response:
                data = response.read()
        if hashlib.sha256(data).hexdigest() != digest:
            raise ValueError(f'Unexpected SHA-256 for {name}')
        if not path.exists():
            path.write_bytes(data)
        return data

    system = 'windows' if windows else 'linux'
    suffix = '.exe' if windows else ''
    for name, version, asset, digest, notice, license_digest in [
        ('restic', 'v0.20.0', 'restic_0.20.0_' + system + '_amd64' + ('.zip' if windows else '.bz2'),
         'bba9061c3dce081701ab353ec8cb73a78be73b71a538aad560f2d1067602b7fe' if windows else
         '0ccd9fa7885074a24603b051e01bf9bd8b5e45d6a1791e9d9887e9e9372107f7',
         'LICENSE', '6f08a01a9fab5b24e139a09f15cc24a73087c7bc09e3bacf099fdf2d767bf897'),
        ('rclone', 'v1.76.1', f'rclone-v1.76.1-{system}-amd64.zip',
         'dd427474e0cdb8bf1461c742340c893f153ec7bede92e5c1c80659248ec1dfa8' if windows else
         '76e009a1d5d9325eeec3f9e0f6140c48f7b06a8cc66cec4d8ce8f1024ffa6c31',
         'COPYING', '8cd2e9e750b90a04b7d82dbbca3930c696ae0309d7c10464f90a44f45754cd04'),
    ]:
        archive = verified(f'https://github.com/{name}/{name}/releases/download/{version}/{asset}',
                           asset, digest)
        license_data = verified(f'https://raw.githubusercontent.com/{name}/{name}/{version}/{notice}',
                                f'{name}-{version}-license.txt', license_digest)
        if asset.endswith('.bz2'):
            data = bz2.decompress(archive)
        else:
            with zipfile.ZipFile(io.BytesIO(archive)) as package:
                member = asset[:-4] + suffix if name == 'restic' else asset[:-4] + '/' + name + suffix
                data = package.read(member)
        executable = binary / (name + suffix)
        executable.write_bytes(data)
        executable.chmod(0o755)
        (licenses / (name + '.txt')).write_bytes(license_data)

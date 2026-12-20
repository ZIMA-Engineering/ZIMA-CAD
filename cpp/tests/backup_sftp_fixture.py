"""Run the optional ZC backup UI contract against an isolated loopback SFTP server."""
from pathlib import Path
import os
import socket
import subprocess
import sys
import tempfile
import time


def verify(runtime, command):
    suffix = '.exe' if os.name == 'nt' else ''
    with tempfile.TemporaryDirectory(prefix='zc-sftp-') as tmp:
        home = Path(tmp)
        (home / '.ssh').mkdir()
        (home / 'server').mkdir()
        for name in ['host', 'fixture.key', 'untrusted.key']:
            subprocess.run(['ssh-keygen', '-q', '-t', 'ed25519', '-N', '', '-f', str(home / name)], check=True)
        with socket.socket() as sock:
            sock.bind(('127.0.0.1', 0))
            port = sock.getsockname()[1]
        host = (home / 'host.pub').read_text(encoding='utf-8')
        (home / '.ssh/known_hosts').write_text(f'[127.0.0.1]:{port} {host}', encoding='utf-8')
        env = {k: v for k, v in os.environ.items() if not k.startswith(('RESTIC_', 'RCLONE_', 'SSH_'))}
        env.update(HOME=tmp, USERPROFILE=tmp, RCLONE_CONFIG='NUL' if os.name == 'nt' else os.devnull)
        flags = subprocess.CREATE_NO_WINDOW if os.name == 'nt' else 0
        server = subprocess.Popen([
            str(runtime / ('rclone' + suffix)), 'serve', 'sftp', str(home / 'server'),
            '--addr', f'127.0.0.1:{port}', '--key', str(home / 'host'),
            '--user', 'tester', '--pass', 'loopback-fixture',
            '--authorized-keys', str(home / 'fixture.key.pub')],
            env=env, creationflags=flags, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        try:
            for _ in range(80):
                if server.poll() is not None:
                    raise RuntimeError(server.stderr.read().decode(errors='replace'))
                try:
                    with socket.create_connection(('127.0.0.1', port), timeout=.25):
                        break
                except OSError:
                    time.sleep(.1)
            else:
                raise RuntimeError('Test SFTP server failed to start')
            env.update(ZIMA_VERIFY_BACKUP_RUN='1', ZIMA_VERIFY_SFTP_HOME=tmp, ZIMA_VERIFY_SFTP_PORT=str(port))
            return subprocess.run(command, env=env).returncode
        finally:
            server.terminate()
            server.wait(timeout=10)


if __name__ == '__main__':
    if len(sys.argv) < 3:
        sys.exit('Usage: backup_sftp_fixture.py RUNTIME_DIR CTEST_COMMAND [ARGS...]')
    sys.exit(verify(Path(sys.argv[1]).resolve(), sys.argv[2:]))

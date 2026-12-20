# Daemon shutdown
import json
import os
from pathlib import Path
import signal
import socket
import subprocess
import sys
import tempfile

for sig in (signal.SIGTERM, signal.SIGINT):
    with tempfile.TemporaryDirectory() as directory, socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM) as notify:
        root = Path(directory)
        address = str(root / 'notify')
        notify.bind(address)
        notify.settimeout(8)
        with socket.socket() as probe:
            probe.bind(('127.0.0.1', 0))
            port = probe.getsockname()[1]
        profile = root / 'config.json'
        profile.write_text(json.dumps(dict(listen_port=port, system_dns=False, default_target='local',
            upstreams=[dict(name='local', type='plain', address='127.0.0.1', port=53535)])))
        with subprocess.Popen([sys.argv[1], '--serve', str(profile)],
                              env=dict(os.environ, NOTIFY_SOCKET=address)) as child:
            try:
                assert b'READY=1' in notify.recv(1024)
                workers = [t for t in Path(f'/proc/{child.pid}/task').iterdir() if t.name != str(child.pid)]
                assert workers, 'no engine workers'
                mask = sum(1 << (s - 1) for s in (signal.SIGTERM, signal.SIGINT))
                for t in workers:
                    value = (t / 'status').read_text().split('SigBlk:')[1].split()[0]
                    assert int(value, 16) & mask == mask, (t, value)
                child.send_signal(sig)
                assert b'STOPPING=1' in notify.recv(1024)
                assert child.wait(timeout=8) == 0
            finally:
                if child.poll() is None:
                    child.kill()
print('TERM and INT stopped cleanly')

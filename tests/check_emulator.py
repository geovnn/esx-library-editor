#!/usr/bin/env python3
"""Real persistent bridge/device smoke test. Uses owned copies and private NVRAM.

Generate dry.esx and song.esx with esx-emulator-fixtures. --factory is only read. Audio volume defaults
zero; a small explicit value also checks the post-frontend signal.
"""
import argparse
from collections import deque
import hashlib
import json
import os
from pathlib import Path
import selectors
import subprocess
import tempfile
import time

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--inputs', required=True, type=Path)
parser.add_argument('--factory', required=True, type=Path)
parser.add_argument('--volume', default='0')
args = parser.parse_args()
root = Path.cwd()
helper = root / 'build/bridge/release/esx-emulator-bridge'
assets = root / 'build/external/NewTribe-SX'
original = args.factory.read_bytes()
dry = (args.inputs / 'dry.esx').read_bytes()
song = (args.inputs / 'song.esx').read_bytes()
edited = bytearray(dry)
edited[0x200:0x208] = b'EDITED  '
results = []

with tempfile.TemporaryDirectory(prefix='esx-interactive-check-') as tmp:
    session = Path(tmp)
    def snapshot(request, data):
        path = session / f'preview-{request}.esx'
        path.write_bytes(data)
        return path
    first = snapshot(1, dry)
    cmd = [str(helper), '--root', str(assets), '--session', str(session),
           '--esx', str(first), '--mode', 'pattern', '--index', '0', '--loop', '1',
           '--duration', '0', '--tube', '0', '--volume', args.volume, '--request', '1']
    with (root / 'build/interactive-device.log').open('w') as err:
        child = subprocess.Popen(cmd, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                 stderr=err, bufsize=0)
        sel = selectors.DefaultSelector()
        sel.register(child.stdout, selectors.EVENT_READ)
        buffer = bytearray()
        queue = deque()
        events = []
        def until(request, state, timeout=60):
            end = time.monotonic() + timeout
            while time.monotonic() < end:
                while queue:
                    p = queue.popleft()
                    assert p[:2] == ['ESXEMU', '2'], p
                    events.append(p)
                    assert p[3] != 'ERROR', p
                    if p[2] == str(request) and p[3] == state:
                        return p
                if not sel.select(.1):
                    assert child.poll() is None, (child.returncode, events[-8:])
                    continue
                chunk = os.read(child.stdout.fileno(), 16384)
                assert chunk, (child.poll(), events[-8:])
                buffer.extend(chunk)
                while b'\n' in buffer:
                    line, _, rest = buffer.partition(b'\n')
                    buffer[:] = rest
                    queue.append(line.decode().split('\t'))
            raise AssertionError(('timeout', request, state, events[-8:]))
        def send(command):
            child.stdin.write((command+'\n').encode())
            child.stdin.flush()
        def play(request, data, index=0, mode='pattern', loop=True, duration=0, boots=None, name=None):
            path = snapshot(request, data)
            start = time.monotonic()
            send(f'PLAY\t{request}\t{mode}\t{index}\t{int(loop)}\t{duration}\t0\t{path.name}')
            ready = until(request, 'READY')
            playing = until(request, 'PLAYING')
            status = until(request, 'PLAYING')
            assert int(status[5]) > int(playing[5]), status
            assert status[8] == 'true', status
            if boots is not None:
                assert int(status[9]) == boots, status
            if name:
                assert name in ready[4], ready
            target = f'S.{index+1:02d}' if mode == 'song' else f'{chr(65+index//64)}.{index%64+1:02d}'
            assert target in ready[4], ready
            result = dict(request=request, mode=mode, index=index, boots=int(status[9]),
                          ready_and_audio_s=round(time.monotonic()-start, 3), status=status)
            results.append(result)
            print('PASS', request, mode, target, 'boots', status[9], flush=True)
            return result
        try:
            ready = until(1, 'READY')
            a = until(1, 'PLAYING')
            b = until(1, 'PLAYING')
            assert int(b[5]) > int(a[5]) and b[8] == 'true' and b[9] == '1', b
            if float(args.volume) > 0:
                assert max(float(a[6]), float(b[6])) > 0, (a, b)
            send('STOP\t2')
            until(2, 'STOPPED', 2)
            time.sleep(.3)
            assert child.poll() is None, 'Stop destroyed reusable session'
            play(3, dry, boots=1)
            play(4, dry, index=64, boots=1)
            play(5, dry, index=255, boots=1)
            play(6, edited, boots=2, name='EDITED')
            play(7, dry, boots=3, name='dry')  # undo
            play(8, edited, boots=4, name='EDITED')  # redo
            play(9, song, mode='song', loop=False, boots=5)
            until(9, 'FINISHED', 12)
            assert child.poll() is None, 'Natural completion destroyed the session'
            play(10, song, mode='pattern', boots=5)
            play(11, song, mode='pattern', loop=False, duration=1, boots=5)
            until(11, 'FINISHED', 3)
            path = snapshot(12, original)
            send(f'PLAY\t12\tpattern\t0\t1\t0\t0\t{path.name}')
            until(12, 'LOADING')
            start = time.monotonic()
            send('STOP\t13')
            until(13, 'STOPPED', 2)
            results.append(dict(stop_during_reload_s=round(time.monotonic()-start, 3)))
            # The next request cancels an older selection/load, with the same child.
            path = snapshot(14, original)
            send(f'PLAY\t14\tpattern\t255\t1\t0\t0\t{path.name}')
            until(14, 'LOADING')
            play(15, edited, name='EDITED')
            assert not any(e[2] == '14' and e[3] == 'PLAYING' for e in events)
            send('STOP\t16')
            until(16, 'STOPPED', 2)
            child.stdin.close()
            child.wait(timeout=3)
            assert child.returncode == 0, child.returncode
        finally:
            if child.poll() is None:
                child.kill()
                child.wait()
        assert args.factory.read_bytes() == original
        report = dict(status='passed', protocol=2, pid=child.pid, helper_processes=1,
                      source_sha256=hashlib.sha256(original).hexdigest(), results=results,
                      limits='Device smoke tests; no subjective listening or physical ESX validation.')
        (root / 'build/interactive-device.json').write_text(json.dumps(report, indent=2)+'\n')
        print('Persistent bridge/device checks passed; source unchanged', flush=True)

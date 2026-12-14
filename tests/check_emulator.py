#!/usr/bin/env python3
"""Real persistent bridge/device smoke test. Uses owned copies and private NVRAM.

Generate dry.esx and song.esx with esx-emulator-fixtures. --factory is only read. Audio volume defaults
zero; a small explicit value also checks the post-frontend signal.
"""
import argparse
import array
import math
from collections import deque
import hashlib
import json
import os
from pathlib import Path
import selectors
import struct
import subprocess
import tempfile
import time

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--inputs', required=True, type=Path)
parser.add_argument('--factory', required=True, type=Path)
parser.add_argument('--volume', default='0')
parser.add_argument('--audio-only', action='store_true')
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
        capture=root/'build/sync-audio.raw'
        environment=dict(os.environ,ESX_EMULATOR_CAPTURE=str(capture))
        child = subprocess.Popen(cmd, env=environment, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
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
                    assert p[:2] == ['ESXEMU', '3'], p
                    events.append(p)
                    assert p[3] != 'ERROR' or (p[2] == str(request) and state == 'ERROR'), p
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
        def probe_audio(current):
            def measure(request, seconds=2.2, frequency=440):
                values=[]
                end=time.monotonic()+seconds
                while time.monotonic()<end:
                    values.append(until(request, 'PLAYING', 3))
                # Measure the actual DSP signal at 440 Hz, excluding its DC
                # offset. A peak meter alone includes the emulated noise floor.
                first,last=int(values[0][11]),int(values[-1][11])
                with capture.open('rb') as raw:
                    raw.seek(first*4);data=raw.read((last-first)*4)
                samples=array.array('h');samples.frombytes(data)
                mono=[(samples[i]+samples[i+1])*.5 for i in range(0,len(samples)-1,2)]
                size=4096
                real=[math.cos(2*math.pi*frequency*i/44100) for i in range(size)]
                imag=[math.sin(2*math.pi*frequency*i/44100) for i in range(size)]
                signal=0.
                for i in range(0,len(mono)-size+1,size):
                    block=mono[i:i+size];mean=sum(block)/size
                    re=sum((v-mean)*w for v,w in zip(block,real));im=sum((v-mean)*w for v,w in zip(block,imag))
                    signal=max(signal,math.hypot(re,im)*2/size)
                return signal, int(values[-1][5])
            def sync(request, data, continuous):
                path=snapshot(request,data)
                start=time.monotonic()
                send(f'SYNC\t{request}\tpattern\t0\t1\t0\t0\t{path.name}')
                ack=until(request,'SYNCED' if continuous else 'READY')
                playing=until(request,'PLAYING')
                assert playing[9]=='1',playing
                results.append(dict(sync_request=request,continuous=continuous,ack_s=round(time.monotonic()-start,4),status=playing,ack=ack))
                return playing
            peak,clock=measure(current)
            off=bytearray(edited);off[0x200+42:0x200+58]=bytes(16)
            playing=sync(16,off,True)
            assert int(playing[5])>clock, 'Step update reset the transport clock'
            quiet,clock=measure(16)
            playing=sync(17,edited,True)
            assert int(playing[5])>clock, 'Undo step update reset the transport clock'
            restored,clock=measure(17)
            assert peak>0 and quiet<peak*.2 and restored>peak*.2, (peak,quiet,restored)
            # Replace just the assigned sample's PCM by silence, then restore it.
            number=struct.unpack_from('>H',edited,0x200+24)[0]
            begin,end=struct.unpack_from('>II',edited,0x1b0100+number*40+8)
            muted=bytearray(edited);muted[0x250000+begin+16:0x250000+end]=bytes(end-begin-16)
            sync(18,muted,False);quiet_pcm,_=measure(18)
            sync(19,edited,False);restored_pcm,_=measure(19)
            assert quiet_pcm<peak*.2 and restored_pcm>peak*.2,(peak,quiet_pcm,restored_pcm)
            # A malformed PCM span must be refused before writing any live data.
            invalid=bytearray(edited);struct.pack_into('>I',invalid,0x1b0100+number*40+8,0xfffffff0)
            path=snapshot(20,invalid)
            send(f'SYNC\t20\tpattern\t0\t1\t0\t0\t{path.name}')
            error=until(20,'ERROR');assert 'PCM' in error[4],error
            play(21,edited,boots=1,name='EDITED')
            results.append(dict(step_audio_peaks=[peak,quiet,restored],pcm_audio_peaks=[quiet_pcm,restored_pcm],invalid_snapshot_rejected=True))
            imported=(args.inputs/'imported.esx').read_bytes()
            deleted=(args.inputs/'deleted.esx').read_bytes()
            play(23,imported,boots=1);added,_=measure(23)
            play(24,deleted,boots=1);removed,_=measure(24)
            assert added>peak*.2 and removed>peak*.2,(peak,added,removed)
            keys=(args.inputs/'keyboard.esx').read_bytes();play(25,keys,boots=1,name='KEYS')
            base_note,note_clock=measure(25)
            high=bytearray(keys)
            for step in (0,4,8,12):high[0x200+348+step]=72
            note=sync(26,high,True);assert int(note[5])>note_clock
            low_after,_=measure(26);high_after,_=measure(26,frequency=880)
            note=sync(27,keys,True);low_restored,clock=measure(27)
            assert base_note>0 and low_after<base_note*.2 and high_after>base_note*.2 and low_restored>base_note*.2,(base_note,low_after,high_after,low_restored)
            gate=bytearray(keys)
            for step in (0,4,8,12):gate[0x200+476+step]=0
            note=sync(28,gate,True);assert int(note[5])>clock
            # Superseded updates must still commit their acknowledged base before
            # the next diff. A last-wins burst also covers an update during RPC.
            path=snapshot(29,keys);send(f'SYNC\t29\tpattern\t0\t1\t0\t0\t{path.name}')
            sync(30,high,True)
            results.append(dict(import_delete_440=[added,removed],keyboard_440_880=[base_note,low_after,high_after,low_restored]))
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
            play(3, edited if args.audio_only else dry, boots=1)
            if not args.audio_only:
                play(4, dry, index=64, boots=1)
                play(5, dry, index=255, boots=1)
                play(6, edited, boots=1, name='EDITED')
                play(7, dry, boots=1, name='dry')  # undo
                play(8, edited, boots=1, name='EDITED')  # redo
                play(9, song, mode='song', loop=False, boots=1, name='SESSION')
                until(9, 'FINISHED', 12)
                assert child.poll() is None, 'Natural completion destroyed the session'
                play(10, song, mode='pattern', boots=1)
                play(11, song, mode='pattern', loop=False, duration=1, boots=1)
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
            probe_audio(3 if args.audio_only else 15)
            send('STOP\t31')
            until(31, 'STOPPED', 2)
            # Song mode can use a different active pattern cache. Exercise its
            # continuous path too, before the first position ends.
            playing=play(32,song,mode='song',boots=1,name='SESSION')
            changed=bytearray(song);changed[0x200+42]^=1
            path=snapshot(33,changed)
            send(f'SYNC\t33\tsong\t0\t1\t0\t0\t{path.name}')
            ack=until(33,'SYNCED');status=until(33,'PLAYING')
            assert status[9]=='1' and int(status[5])>int(playing['status'][5]),status
            results.append(dict(song_continuous=True,status=status,ack=ack))
            send('STOP\t34')
            until(34, 'STOPPED', 2)
            child.stdin.close()
            child.wait(timeout=3)
            assert child.returncode == 0, child.returncode
        finally:
            if child.poll() is None:
                child.kill()
                child.wait()
        assert args.factory.read_bytes() == original
        report = dict(status='passed', protocol=3, pid=child.pid, helper_processes=1,
                      source_sha256=hashlib.sha256(original).hexdigest(), results=results,
                      limits='Device smoke tests; no subjective listening or physical ESX validation.')
        (root / 'build/interactive-device.json').write_text(json.dumps(report, indent=2)+'\n')
        print('Persistent bridge/device checks passed; source unchanged', flush=True)

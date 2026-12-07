#!/usr/bin/env python3
"""Independent integration check against a user-supplied ESX, never writes it."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile
import wave

parser = argparse.ArgumentParser()
parser.add_argument("--inspect", required=True, type=Path)
parser.add_argument("--fixture", required=True, type=Path)
parser.add_argument("--report", type=Path)
args = parser.parse_args()
raw = args.fixture.read_bytes()
before = hashlib.sha256(raw).hexdigest()
result = subprocess.run([str(args.inspect), str(args.fixture)], check=True, text=True, capture_output=True)
assert not result.stderr, result.stderr
rows = [line.split('\t') for line in result.stdout.splitlines()[1:]]
expected = []
for base, size, count, channels in [(0x1b0100, 40, 256, 1), (0x1b2900, 44, 128, 2)]:
    for slot in range(count):
        p = base + slot * size
        a, z = struct.unpack_from('>2I', raw, p + 8)
        if a == 0xffffffff or z <= a:
            continue
        rate = struct.unpack_from('>I', raw, p + (28 if channels == 1 else 32))[0]
        offsets = [(a, z)]
        if channels == 2:
            offsets.append(struct.unpack_from('>2I', raw, p + 16))
        expected.append(dict(slot=f'{slot:03}' + ('S' if channels == 2 else ''),
                             name=raw[p:p+8].split(b'\x00')[0].decode('latin1').rstrip(' '),
                             rate=rate, frames=(z-a-16)//2, channels=channels, offsets=offsets))
assert len(rows) == len(expected)
for row, e in zip(rows, expected):
    assert row[:2] == [e['slot'], e['name']], (row, e)
    assert int(row[2]) == e['rate'] and int(row[3]) == e['frames'], (row, e)
    assert abs(float(row[4]) - e['frames']/e['rate']) < 0.0001
chosen = {}
for e in expected:
    chosen.setdefault((e['channels'], e['rate']), e)
if expected:
    longest = max(expected, key=lambda e: e['frames']/e['rate'])
    chosen[('longest', 0)] = longest
checked = []
with tempfile.TemporaryDirectory(prefix='esx-check-') as tmp:
    for index, e in enumerate(chosen.values()):
        output = Path(tmp) / f'{index}.wav'
        subprocess.run([str(args.inspect), str(args.fixture), '--wav', e['slot'], str(output)], check=True, capture_output=True)
        planes = [raw[0x250000+a+16:0x250000+z] for a, z in e['offsets']]
        reference = bytearray(e['frames']*e['channels']*2)
        for ch, plane in enumerate(planes):
            reference[ch*2::e['channels']*2] = plane[1::2]
            reference[ch*2+1::e['channels']*2] = plane[::2]
        with wave.open(str(output), 'rb') as wav:
            assert wav.getnchannels() == e['channels'] and wav.getsampwidth() == 2
            assert wav.getframerate() == e['rate'] and wav.getnframes() == e['frames']
            assert wav.readframes(e['frames']) == reference, e['slot']
        checked.append(e['slot'])
after = hashlib.sha256(args.fixture.read_bytes()).hexdigest()
assert before == after, 'Source file changed'
report = dict(sha256=before, source_unchanged=True, samples_checked=len(expected),
              mono=sum(e['channels']==1 for e in expected), stereo=sum(e['channels']==2 for e in expected),
              sample_rates_hz=sorted({e['rate'] for e in expected}),
              audio_bytes=sum(e['frames']*e['channels']*2 for e in expected),
              wav_pcm_verified_slots=checked, warnings=[])
if args.report:
    args.report.write_text(json.dumps(report, indent=2)+'\n')
print(json.dumps(report, indent=2))

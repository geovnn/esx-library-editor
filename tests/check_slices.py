#!/usr/bin/env python3
"""Independent byte-level check of slice_panel_tests' saved factory copy.

The native scenario assigns factory sample 102 slice 2 to A.01 Drum 1,
then splits its first slice at its midpoint and sets duration to 32 steps.
This checker reconstructs that result without using esx_core.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--fixture', required=True, type=Path)
parser.add_argument('--edited', required=True, type=Path)
parser.add_argument('--report', type=Path)
args = parser.parse_args()
raw = args.fixture.read_bytes()
actual = args.edited.read_bytes()
expected = bytearray(raw)
number = 102
header = 0x1b0100 + number * 40
table = 0x1b4200 + number * 2048
assert raw[header + 37] == 2, 'Expected factory sample 102 with two slices'
start, = struct.unpack_from('>I', raw, table)
length, = struct.unpack_from('>I', raw, table + 8)
point = start + length // 2
struct.pack_into('>H', expected, 0x200 + 24, number)
expected[0x200 + 26] = 1
remapped = 0
for pattern in range(256):
    for row in range(11):
        part = 24 + row * 34 if row < 9 else 330 + (row - 9) * 274
        offset = 0x200 + pattern * 4280 + part
        assigned, = struct.unpack_from('>H', expected, offset)
        selection = expected[offset + 2]
        if assigned == number and selection == 1:
            expected[offset + 2] = 2
            remapped += 1
# Shift untouched records exactly, then recalculate only the split halves.
expected[table + 32:table + 48] = raw[table + 16:table + 32]
expected[table + 16:table + 32] = raw[table:table + 16]
struct.pack_into('>I', expected, table + 8, point - start)
struct.pack_into('>I', expected, table + 16, point)
struct.pack_into('>I', expected, table + 24, start + length - point)
# Independent implementation: evaluate every neighbourhood directly (the native
# implementation uses a sliding sum). All PCM reads are inside the region.
audio_start, audio_end = struct.unpack_from('>2I', raw, header + 8)
pcm = struct.unpack_from(f'>{(audio_end - audio_start - 16) // 2}h', raw,
                         0x250000 + audio_start + 16)
metadata = []
for region in range(2):
    offset = table + region * 16
    first_frame, _, extent, _ = struct.unpack_from('>4I', expected, offset)
    values = pcm[first_frame:first_frame + extent]
    loop, gain = extent, 65536
    if extent >= 1320:
        first = extent - min(8192, max(528, extent // 2))
        scores = [(abs(sum(values[i-88:i]) - sum(values[i+1:i+89])), -i)
                  for i in range(first, first + 264)]
        loop = -min(scores)[1]
        tail_peak = max(map(abs, values[-264:]))
        peak = max(tail_peak, max(map(abs, values[loop:])))
        gain = tail_peak * 65536 // peak if peak else 65536
    struct.pack_into('>I', expected, offset + 4, loop)
    struct.pack_into('>I', expected, offset + 12, gain)
    metadata.append(dict(loop=loop, length=extent, gain_q16=gain))
expected[header + 37] = 3
expected[header + 39] = 32
assert actual == expected, 'Native saved copy differs from independent expected bytes'
assert actual[0x250000:] == raw[0x250000:], 'Audio section changed'
assert args.fixture.read_bytes() == raw, 'Source fixture changed'
report = dict(status='passed', source_sha256=hashlib.sha256(raw).hexdigest(),
              edited_sha256=hashlib.sha256(actual).hexdigest(),
              remapped_references=remapped, split_frame=point, tail_metadata=metadata,
              changed_bytes=sum(a != b for a, b in zip(raw, actual)),
              pcm_and_unrelated_bytes_preserved=True)
if args.report:
    args.report.write_text(json.dumps(report, indent=2) + '\n')
print(json.dumps(report, indent=2))

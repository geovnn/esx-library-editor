#!/usr/bin/env python3
"""Check real ESX copy saves and an isolated eight-byte rename independently."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import tempfile

parser = argparse.ArgumentParser()
parser.add_argument('--inspect', type=Path, required=True)
parser.add_argument('--fixture', type=Path, required=True)
parser.add_argument('--report', type=Path)
args = parser.parse_args()
executable = str(args.inspect.resolve())
fixture = args.fixture.resolve()
raw = fixture.read_bytes()
original_hash = hashlib.sha256(raw).hexdigest()

def run(path, *arguments, success=True):
    result = subprocess.run([executable, str(path), *map(str, arguments)], capture_output=True, text=True)
    assert (result.returncode == 0) == success, result.stdout + result.stderr
    return result

rows = [line.split('\t') for line in run(fixture).stdout.splitlines()[1:]]
assert rows, 'The fixture needs at least one populated sample'
slot = rows[0][0]
stereo = slot.endswith('S')
offset = (0x1b2900 + int(slot[:-1])*44) if stereo else (0x1b0100 + int(slot)*40)
new_name = 'TEST-BD1' if rows[0][1] != 'TEST-BD1' else 'TEST-BD2'
expected = bytearray(raw)
expected[offset:offset+8] = new_name.encode('ascii')

with tempfile.TemporaryDirectory(prefix='esx-edits-') as folder:
    folder = Path(folder)
    unchanged, changed = folder/'roundtrip.esx', folder/'renamed.esx'
    run(fixture, '--save-copy', unchanged)
    assert unchanged.read_bytes() == raw, 'Unchanged save altered original bytes'
    run(fixture, '--rename', slot, new_name, changed)
    assert changed.read_bytes() == expected, 'Rename changed bytes outside the selected name'
    reopened = [line.split('\t') for line in run(changed).stdout.splitlines()[1:]]
    assert len(reopened) == len(rows)
    assert reopened[0][1] == new_name and reopened[0][2:] == rows[0][2:]
    assert reopened[1:] == rows[1:], 'Other samples changed on reopening'
    run(fixture, '--wav', slot, folder/'before.wav')
    run(changed, '--wav', slot, folder/'after.wav')
    assert (folder/'before.wav').read_bytes() == (folder/'after.wav').read_bytes()
    run(fixture, '--rename', slot, 'TOO-LONG-NAME', folder/'invalid.esx', success=False)
    assert not (folder/'invalid.esx').exists(), 'An invalid name produced a file'
    run(fixture, '--rename', slot, 'A', unchanged, success=False)
    assert unchanged.read_bytes() == raw, 'Unconfirmed overwrite changed the destination'
    # The protected-source test uses our disposable local copy.
    run(unchanged, '--rename', slot, 'A', unchanged, success=False)
    assert unchanged.read_bytes() == raw, 'The loaded source was overwritten'

assert hashlib.sha256(fixture.read_bytes()).hexdigest() == original_hash
changed_offsets = [i for i, (a, b) in enumerate(zip(raw, expected)) if a != b]
assert all(offset <= i < offset+8 for i in changed_offsets)
report = dict(source_sha256=original_hash, source_unchanged=True,
              roundtrip_identical=True, renamed_slot=slot, renamed_name=new_name,
              permitted_byte_range=[offset, offset+7], changed_byte_offsets=changed_offsets,
              other_samples_unchanged=True, exported_audio_identical=True,
              invalid_name_rejected=True, existing_destination_protected=True,
              loaded_source_protected=True)
if args.report:
    args.report.write_text(json.dumps(report, indent=2)+'\n')
print(json.dumps(report, indent=2))

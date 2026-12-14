#!/usr/bin/env python3
"""Exercise real ESX/WAV reads and writes through Unicode command-line paths."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import tempfile


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--inspect',required=True,type=Path)
    parser.add_argument('--fixture',required=True,type=Path)
    parser.add_argument('--report',type=Path)
    args=parser.parse_args()
    executable=args.inspect.resolve(strict=True)
    fixture=args.fixture.resolve(strict=True)
    original=fixture.read_bytes()
    digest=hashlib.sha256(original).hexdigest()
    def run(*arguments):
        result=subprocess.run([str(executable),*map(str,arguments)],capture_output=True,encoding='utf-8',errors='replace')
        if result.returncode:
            raise RuntimeError(f'Command failed ({result.returncode}): {arguments}\n{result.stdout}{result.stderr}')
        return result.stdout
    reference=run(fixture)
    rows=reference.splitlines()[1:]
    if not rows: raise RuntimeError('The fixture needs a populated sample')
    slot=rows[0].split('\t')[0]
    with tempfile.TemporaryDirectory(prefix='esx-paths-') as tmp:
        folder=Path(tmp)/'Campioni è 日本 🎵'
        folder.mkdir()
        source=folder/'Librería originale.esx'
        shutil.copyfile(fixture,source)
        assert run(source)==reference,'Unicode-path inspection differs from the original'
        copy=folder/'Copia già verificata.esx'
        run(source,'--save-copy',copy)
        assert copy.read_bytes()==original,'Unicode-path roundtrip changed bytes'
        renamed=folder/'Rinominata 音.esx'
        run(source,'--rename',slot,'PATH-OK',renamed)
        assert run(renamed).splitlines()[1].split('\t')[1]=='PATH-OK'
        before=folder/'Audio originale è.wav'
        after=folder/'Audio 音 🎵.wav'
        run(source,'--wav',slot,before)
        run(renamed,'--wav',slot,after)
        assert before.read_bytes()==after.read_bytes(),'Rename changed exported audio'
        replaced=folder/'Sostituzione identica 音.esx'
        run(renamed,'--replace',before,slot,replaced)
        assert replaced.read_bytes()==renamed.read_bytes(),'Identical WAV replacement changed bytes'
        deleted=folder/'Eliminata già verificata.esx'
        run(replaced,'--delete',slot,deleted,'--allow-assigned')
        remaining=run(deleted).splitlines()[1:]
        assert len(remaining)==len(rows)-1 and all(r.split('\t')[0]!=slot for r in remaining)
        assert source.read_bytes()==original,'Disposable source was modified'
    assert hashlib.sha256(fixture.read_bytes()).hexdigest()==digest,'Original fixture was modified'
    report=dict(status='passed',source_sha256=digest,source_unchanged=True,
                unicode_paths='spaces, accents, CJK and supplementary-plane characters',
                verified=['inspection','byte-identical save','rename and reopen','WAV export',
                          'WAV replacement input','deletion and reopen'])
    if args.report: args.report.write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    print(json.dumps(report,indent=2))


if __name__=='__main__':main()

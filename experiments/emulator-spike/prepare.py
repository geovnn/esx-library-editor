#!/usr/bin/env python3
"""Fetch only pinned upstream test dependencies, all under ignored build/."""
import hashlib,json,urllib.request
from pathlib import Path
COMMIT='7034dd34115604fee83b7f529910aac5fffccfb6'
BASE='https://raw.githubusercontent.com/vxdy/NewTribe-SX/'+COMMIT+'/'
ROOT=Path('build/external/NewTribe-SX');ROOT.mkdir(parents=True,exist_ok=True)
req=urllib.request.Request('https://api.github.com/repos/vxdy/NewTribe-SX/git/trees/'+COMMIT+'?recursive=1',headers={'User-Agent':'open-electribe-isolated-benchmark'})
tree=json.load(urllib.request.urlopen(req))
manifest={'commit':COMMIT,'files':[]}
for entry in tree['tree']:
    p=entry['path']
    if entry['type']!='blob':continue
    selected=(p in ['README.md','LICENSE'] or p.startswith('emu-sx/core/') or p.startswith('emu-sx/app/src/') or p.startswith('firmware/factory/sd/') or p=='firmware/sd/emutest_sd.py' or (p.startswith('emu-sx/') and p.count('/')==1 and p.endswith(('.py','.json'))))
    if not selected:continue
    target=ROOT/p;target.parent.mkdir(parents=True,exist_ok=True)
    data=target.read_bytes() if target.exists() else urllib.request.urlopen(BASE+p).read()
    assert hashlib.sha1(f'blob {len(data)}\0'.encode()+data).hexdigest()==entry['sha'],p
    target.write_bytes(data);manifest['files'].append({'path':p,'size':len(data),'sha256':hashlib.sha256(data).hexdigest()})
(ROOT/'download-manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
print('Pinned and verified',len(manifest['files']),'files; firmware remains external to editor.')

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

# Generate an adapter extension without changing the verified upstream files.
source=(ROOT/'emu-sx/app/src/machine.rs').read_text()
def replace_once(before,after):
    global source
    assert source.count(before)==1, before
    source=source.replace(before,after)
replace_once('struct Inner {','struct Inner {\n    live_update: Mutex<Option<live::Update>>,')
replace_once('inner: Arc::new(Inner {','inner: Arc::new(Inner {\n                live_update: Mutex::new(None),')
replace_once('while !stop.load(Ordering::Relaxed) {\n        if inner.paused', 'while !stop.load(Ordering::Relaxed) {\n        live::poll(&mut m, &inner);\n        if inner.paused')
module=Path('emulator/bridge/src/live_memory.rs').resolve()
source+='\n#[path = '+json.dumps(str(module))+']\npub mod live;\n'
Path('build/live-machine.rs').write_text(source)
print('Prepared thread-bound stock SD synchronization adapter.')

#!/usr/bin/env python3
"""Download pinned research inputs, never into product source directories."""
import concurrent.futures,hashlib,json,urllib.request
from pathlib import Path
COMMIT='7034dd34115604fee83b7f529910aac5fffccfb6'
ROOT=Path('build/external/NewTribe-SX');ROOT.mkdir(parents=True,exist_ok=True)
request=urllib.request.Request('https://api.github.com/repos/vxdy/NewTribe-SX/git/trees/'+COMMIT+'?recursive=1',headers={'User-Agent':'esx-library-editor-slice-research'})
tree=json.load(urllib.request.urlopen(request))
def selected(p):
 return p in ['LICENSE','README.md','firmware/sd/c/README.md','firmware/include/sh3_arch.h','emu-sx/keymap.json','emu-sx/app/src/machine.rs','emu-sx/app/src/metrics.rs'] or p.startswith('emu-sx/core/') or p.startswith('firmware/sd/c/src/') or p.startswith('firmware/factory/sd/')
def fetch(e):
 p=e['path'];out=ROOT/p;data=out.read_bytes() if out.exists() else urllib.request.urlopen('https://raw.githubusercontent.com/vxdy/NewTribe-SX/'+COMMIT+'/'+p).read()
 assert hashlib.sha1(f'blob {len(data)}\0'.encode()+data).hexdigest()==e['sha'],p
 out.parent.mkdir(parents=True,exist_ok=True);out.write_bytes(data)
 return {'path':p,'size':len(data),'sha256':hashlib.sha256(data).hexdigest()}
entries=[x for x in tree['tree'] if x['type']=='blob' and selected(x['path'])]
with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:files=list(pool.map(fetch,entries))
(ROOT/'research-manifest.json').write_text(json.dumps({'commit':COMMIT,'files':files},indent=2)+'\n')
Path('build/slice-machine.rs').write_text((ROOT/'emu-sx/app/src/machine.rs').read_text()+'\ninclude!("../experiments/slice-fields/driver/probe.rs");\n')
print('Verified',len(files),'pinned files and prepared an instrumented adapter copy under build/.')

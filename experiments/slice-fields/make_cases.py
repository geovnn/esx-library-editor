#!/usr/bin/env python3
"""Generate single-variable mutations and stock producer calls, on copies only."""
import argparse,hashlib,json,struct
from pathlib import Path
parser=argparse.ArgumentParser();parser.add_argument('fixture',type=Path);args=parser.parse_args()
source=args.fixture.resolve();b=source.read_bytes();out=Path('build/audio');out.mkdir(exist_ok=True)
inputs=Path('build/inputs');inputs.mkdir(exist_ok=True);requests=Path('build/requests');requests.mkdir(exist_ok=True)
manifest=[];record_at=0x1b4200+102*2048
for mode in ['drum','slice','all','keyboard']:
    original=(inputs/(mode+'.esx')).read_bytes()
    for name,field,value in [('base',None,None),('base-repeat',None,None),('loop-0',4,0),('loop-2048',4,2048),('loop-6000',4,6000),('gain-0',12,0),('gain-quarter',12,16384),('gain-half',12,32768),('gain-unity',12,65536),('end-4096',8,4096)]:
        data=bytearray(original)
        if field is not None:struct.pack_into('>I',data,record_at+field,value)
        changed=[i for i,(a,z) in enumerate(zip(original,data)) if a!=z]
        if field is None:assert not changed
        else:assert changed and all(record_at+field<=i<record_at+field+4 for i in changed)
        stem=mode+'-'+name;file=(inputs/(stem+'.esx')).resolve();file.write_bytes(data)
        request=requests/(stem+'.json');request.write_text(json.dumps({'mode':'render','fixture':str(file),'pcm':str((out/(stem+'.pcm')).resolve()),'seconds':2}))
        manifest.append({'id':stem,'request':str(request),'mode':mode,'changed_field':field,'changed_bytes':changed,'value':value,'record':list(struct.unpack_from('>4I',data,record_at)),'sha256':hashlib.sha256(data).hexdigest()})
Path('build/audio-cases.json').write_text(json.dumps(manifest,indent=2)+'\n')
items=[];inventory=[]
for n in range(256):
    h=0x1b0100+n*40;a,z=struct.unpack_from('>2I',b,h+8);count=b[h+37]
    if a==0xffffffff or a==z or not count:continue
    records=[struct.unpack_from('>4I',b,0x1b4200+n*2048+i*16) for i in range(count)];frames=(z-a-16)//2
    for i,r in enumerate(records):
        end=records[i+1][0] if i+1<len(records) else frames+1
        items.append({'sample':n,'slice':i,'start':r[0],'count':end-r[0],'expected':list(r[1:])})
        inventory.append({'sample':n,'name':b[h:h+8].decode('ascii').rstrip(),'slice':i,'record':list(r),'source_count':end-r[0]})
Path('build/generate-request.json').write_text(json.dumps({'mode':'generate','fixture':str(source),'items':items},indent=2)+'\n')
Path('build/inventory.json').write_text(json.dumps({'fixture_sha256':hashlib.sha256(b).hexdigest(),'sliced_samples':len(set(x['sample'] for x in items)),'regions':inventory},indent=2)+'\n')
print('Prepared',len(manifest),'audio cases and',len(items),'producer calls')

boundary={'mode':'generate','fixture':str(source),'items':[{'sample':102,'slice':-1,'start':0,'count':n} for n in [1,512,1319,1320,1321,2048,4096,8192,16129]]}
Path('build/boundary-request.json').write_text(json.dumps(boundary,indent=2)+'\n')

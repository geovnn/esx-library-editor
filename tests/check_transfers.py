#!/usr/bin/env python3
"""Independent byte-level checks for ESX sample copies/moves, including UI output."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile
import wave

BASE=0x250000

def samples(b):
    out={}
    for first,size,count,ch in [(0x1b0100,40,256,1),(0x1b2900,44,128,2)]:
        for n in range(count):
            h=first+n*size;a,z=struct.unpack_from('>2I',b,h+8)
            if a==0xffffffff or z<=a:continue
            frames=(z-a-16)//2;pad=2 if frames%2 else 4
            pointers=[struct.unpack_from('>2I',b,h+8+c*8) for c in range(ch)]
            header=bytearray(b[h:h+size]);header[8:8+8*ch]=bytes(8*ch)
            blocks=[]
            for c,(a,z) in enumerate(pointers):
                assert struct.unpack_from('>3I',b,BASE+a)==(0x80007fff,a,z)
                assert b[BASE+a+12:BASE+a+14]==bytes([n,0 if ch==1 else c+1])
                block=bytearray(b[BASE+a:BASE+z+pad]);block[4:12]=bytes(8);block[12]=0;blocks.append(bytes(block))
            slot=f'{n:03}'+('S' if ch==2 else '')
            out[slot]=dict(h=h,size=size,ch=ch,frames=frames,header=bytes(header),blocks=blocks,
                           slice=b[0x1b4200+n*2048:0x1b4200+(n+1)*2048] if ch==1 else b'')
    return out

def number(slot):return int(slot.rstrip('S'))+(256 if slot.endswith('S') else 0)
def offset(p,k):return 0x200+p*4280+(24+k*34 if k<9 else 330+(k-9)*274 if k<11 else 878+(k-11)*32)

def verify(before,after,source,target,move):
    old=samples(before);new=samples(after);assert source in old and target not in old
    expected=set(old)|{target}
    if move:expected.remove(source)
    assert set(new)==expected
    for slot,n in new.items():
        original=old[source if slot==target else slot]
        for key in ['ch','frames','header','blocks','slice']:assert n[key]==original[key],(slot,key)
    allowed=bytearray(BASE)
    allowed[0x1b0020:0x1b002c]=b'\1'*12
    for s in old.values():allowed[s['h']+8:s['h']+8+8*s['ch']]=b'\1'*(8*s['ch'])
    target_header=new[target]['h'];allowed[target_header:target_header+new[target]['size']]=b'\1'*new[target]['size']
    if new[target]['ch']==1:
        h=0x1b4200+int(target)*2048;allowed[h:h+2048]=b'\1'*2048
    if move:
        s=old[source];allowed[s['h']:s['h']+s['size']]=b'\1'*s['size']
        h=s['h'];blank=bytearray(s['size']);blank[:8]=b' '*8
        struct.pack_into('>I',blank,8,0xffffffff)
        if s['ch']==2:struct.pack_into('>I',blank,16,0xffffffff)
        struct.pack_into('>I',blank,28 if s['ch']==1 else 32,44100);blank[36 if s['ch']==1 else 40]=128
        assert after[h:h+s['size']]==blank,'Source header not cleared'
        if s['ch']==1:
            h=0x1b4200+int(source)*2048;allowed[h:h+2048]=b'\1'*2048;assert after[h:h+2048]==bytes(2048)
    changed_parts=0;changed_patterns=set()
    for p in range(256):
        for k in range(14):
            h=offset(p,k);a=struct.unpack_from('>H',before,h)[0];b=struct.unpack_from('>H',after,h)[0]
            expected=number(target) if move and a==number(source) else a
            assert b==expected,(p,k,a,b,expected)
            if b!=a:allowed[h:h+2]=b'\1\1';changed_parts+=1;changed_patterns.add(p)
    assert all(a==b or allowed[i] for i,(a,b) in enumerate(zip(before[:BASE],after[:BASE]))),'Unexpected non-audio changes'
    mono=sum(s['ch']==1 for s in new.values());stereo=len(new)-mono
    assert struct.unpack_from('>2I',after,0x1b0020)==(mono,stereo)
    end=struct.unpack_from('>I',after,0x1b0028)[0]
    assert len(after)==BASE+end+16
    assert struct.unpack_from('>4I',after,len(after)-16)==(0x80007fff,end,0x017ffffe,0x00ffffff)
    assert len(after)-len(before)==(0 if move else sum(len(b) for b in old[source]['blocks']))
    return dict(source=source,destination=target,move=move,survivors_verified=len(new)-1,
                pcm_padding_flags_headers_and_slice_preserved=True,changed_assignments=changed_parts,
                changed_patterns=len(changed_patterns),other_pattern_song_global_reserved_bytes_unchanged=True)

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--inspect',type=Path);p.add_argument('--fixture',type=Path)
    p.add_argument('--before',type=Path);p.add_argument('--after',type=Path);p.add_argument('--source');p.add_argument('--destination');p.add_argument('--move',action='store_true');p.add_argument('--report',type=Path)
    a=p.parse_args()
    if a.before:
        if not (a.after and a.source and a.destination):p.error('UI check needs --before --after --source --destination [--move]')
        report=verify(a.before.read_bytes(),a.after.read_bytes(),a.source,a.destination,a.move)
    else:
        if not (a.inspect and a.fixture):p.error('Integration check needs --inspect --fixture')
        exe=str(a.inspect.resolve());fixture=a.fixture.resolve();raw=fixture.read_bytes();digest=hashlib.sha256(raw).hexdigest();cases=[]
        def run(path,*args,ok=True):
            r=subprocess.run([exe,str(path),*map(str,args)],capture_output=True,encoding='utf-8',errors='replace')
            assert (r.returncode==0)==ok,r.stdout+r.stderr
            return r
        with tempfile.TemporaryDirectory(prefix='esx-transfers-') as tmp:
            folder=Path(tmp);original=samples(raw);source=next(s for s in original if not s.endswith('S'))
            dest=next(f'{n:03}' for n in range(256) if f'{n:03}' not in original)
            for move in [False,True]:
                result=folder/('moved.esx' if move else 'copied.esx')
                preview=run(fixture,'--move-preview' if move else '--copy-preview',source,dest)
                assert 'assignments_to_update=' in preview.stdout
                run(fixture,'--move' if move else '--copy',source,dest,result,'--allow-assigned-target')
                cases.append(verify(raw,result.read_bytes(),source,dest,move))
                roundtrip=folder/('move-roundtrip.esx' if move else 'copy-roundtrip.esx');run(result,'--save-copy',roundtrip);assert roundtrip.read_bytes()==result.read_bytes()
                for slot,name in [(source,'before'),(dest,'after')]:run(fixture if name=='before' else result,'--wav',slot,folder/f'{move}-{name}.wav')
                assert (folder/f'{move}-before.wav').read_bytes()==(folder/f'{move}-after.wav').read_bytes()
            # Stereo created through the public importer, then copied/moved.
            wav=folder/'stereo.wav'
            with wave.open(str(wav),'wb') as w:w.setparams((2,2,32000,0,'NONE','not compressed'));w.writeframes(struct.pack('<10h',-32768,32767,-1,1,0,0,123,-456,30000,-30000))
            stereo_slots=[f'{n:03}S' for n in range(128) if f'{n:03}S' not in original];assert len(stereo_slots)>=2
            st,dt=stereo_slots[:2];baseline=folder/'stereo-base.esx';run(fixture,'--import',wav,st,'ST-BASE',baseline)
            stereo_data=bytearray(baseline.read_bytes())
            for pat,part in [(254,9),(254,10),(253,11)]:struct.pack_into('>H',stereo_data,offset(pat,part),number(st))
            baseline.write_bytes(stereo_data)
            for move in [False,True]:
                result=folder/f'stereo-{move}.esx';run(baseline,'--move' if move else '--copy',st,dt,result,'--allow-assigned-target');cases.append(verify(baseline.read_bytes(),result.read_bytes(),st,dt,move))
            # Nontrivial loop/stretch/slice/reserved data and unusual flags/padding.
            rich=bytearray(raw);src=original[source];h=src['h'];struct.pack_into('>3I',rich,h+16,1,src['frames']-2,2);rich[h+34]=1;rich[h+35]=0x57;rich[h+36]=11;rich[h+37:h+40]=b'\1\2\3'
            sh=0x1b4200+int(source)*2048;rich[sh:sh+2048]=bytes((n*17+3)%256 for n in range(2048))
            start,end=struct.unpack_from('>2I',rich,h+8);rich[BASE+start+14:BASE+start+16]=b'\x12\x34';rich[BASE+end]=0x5a
            rich_path=folder/'rich.esx';rich_path.write_bytes(rich)
            for move in [False,True]:
                result=folder/f'rich-{move}.esx';run(rich_path,'--move' if move else '--copy',source,dest,result,'--allow-assigned-target');cases.append(verify(rich,result.read_bytes(),source,dest,move))
            # Add an existing reference to the empty destination; consent is mandatory.
            assigned=bytearray(raw);struct.pack_into('>H',assigned,offset(255,13),number(dest));assigned_path=folder/'assigned.esx';assigned_path.write_bytes(assigned)
            for move in [False,True]:
                result=folder/f'assigned-{move}.esx';run(assigned_path,'--move' if move else '--copy',source,dest,result,ok=False);assert not result.exists()
                run(assigned_path,'--move' if move else '--copy',source,dest,result,'--allow-assigned-target');cases.append(verify(assigned,result.read_bytes(),source,dest,move))
            for action,src,dst in [('--copy',source,source),('--move',source,st),('--copy','999',dest),('--move','255S',dt)]:
                result=folder/'invalid.esx';run(fixture,action,src,dst,result,ok=False);assert not result.exists()
            run(fixture,'--move',source,dest,fixture,'--allow-assigned-target',ok=False)
        assert hashlib.sha256(fixture.read_bytes()).hexdigest()==digest
        report=dict(status='passed',source_sha256=digest,source_unchanged=True,cases=cases,exported_wav_identical=True,reopened_save_identical=True,assigned_target_requires_consent=True,invalid_transfers_create_no_output=True,original_overwrite_rejected=True)
    if a.report:a.report.write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    print(json.dumps(report,indent=2))

if __name__=='__main__':main()

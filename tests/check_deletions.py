#!/usr/bin/env python3
"""Independent ESX deletion verification; never writes the supplied fixture."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile
import wave

AUDIO_BASE=0x250000

def samples(b):
    found={}
    for base,size,count,ch in [(0x1b0100,40,256,1),(0x1b2900,44,128,2)]:
        for n in range(count):
            h=base+n*size;a,z=struct.unpack_from('>2I',b,h+8)
            if a==0xffffffff or a==z:continue
            pairs=[(a,z)]
            if ch==2:pairs.append(struct.unpack_from('>2I',b,h+16))
            frames=(z-a-16)//2;pad=2 if frames%2 else 4
            number=n+(256 if ch==2 else 0)
            found[number]=dict(header=h,size=size,channels=ch,frames=frames,
                rate=struct.unpack_from('>I',b,h+(32 if ch==2 else 28))[0],
                slot=f'{n:03}'+('S' if ch==2 else ''),
                pcm=[b[AUDIO_BASE+a+16:AUDIO_BASE+z] for a,z in pairs],
                padding=[b[AUDIO_BASE+z:AUDIO_BASE+z+pad] for a,z in pairs],
                flags=[b[AUDIO_BASE+a+12:AUDIO_BASE+a+16] for a,z in pairs])
            for k,(a,z) in enumerate(pairs):
                assert struct.unpack_from('>3I',b,AUDIO_BASE+a)==(0x80007fff,a,z)
                assert b[AUDIO_BASE+a+12:AUDIO_BASE+a+14]==bytes([n,0 if ch==1 else k+1])
    return found

def assigned(b):
    result={}
    for p in range(256):
        for k in range(14):
            off=24+k*34 if k<9 else 330+(k-9)*274 if k<11 else 878+(k-11)*32
            n=struct.unpack_from('>H',b,0x200+p*4280+off)[0]
            result.setdefault(n,set()).add(p)
    return result

def verify(before,after,deleted):
    old=samples(before);new=samples(after);deleted=set(deleted)
    assert new.keys()==old.keys()-deleted
    mask=bytearray(AUDIO_BASE);mask[0x1b0020:0x1b002c]=b'\1'*12
    reclaimed=0
    for n,s in old.items():
        h=s['header'];ch=s['channels']
        if n in deleted:
            mask[h:h+s['size']]=b'\1'*s['size']
            assert after[h:h+8]==b' '*8
            assert struct.unpack_from('>2I',after,h+8)==(0xffffffff,0)
            if ch==2:assert struct.unpack_from('>2I',after,h+16)==(0xffffffff,0)
            else:
                a=0x1b4200+n*2048;mask[a:a+2048]=b'\1'*2048
                assert after[a:a+2048]==bytes(2048)
            reclaimed+=(16+s['frames']*2+(2 if s['frames']%2 else 4))*ch
        else:
            t=new[n]
            for key in ['channels','frames','rate','pcm','padding','flags']:assert s[key]==t[key],(n,key)
            # Relocation is the only permitted change in a survivor's header.
            mask[h+8:h+8+ch*8]=b'\1'*(ch*8)
    assert len(before)-len(after)==reclaimed
    assert all(a==b or mask[n] for n,(a,b) in enumerate(zip(before[:AUDIO_BASE],after[:AUDIO_BASE]))),'Unexpected non-sample change'
    mono=sum(s['channels']==1 for s in new.values());stereo=len(new)-mono
    end=len(after)-AUDIO_BASE-16
    assert struct.unpack_from('>3I',after,0x1b0020)==(mono,stereo,end)
    assert struct.unpack_from('>4I',after,len(after)-16)==(0x80007fff,end,0x017ffffe,0x00ffffff)
    return len(new),reclaimed

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--inspect',required=True,type=Path)
    parser.add_argument('--fixture',required=True,type=Path)
    parser.add_argument('--report',type=Path)
    args=parser.parse_args();exe=str(args.inspect.resolve());source=args.fixture.resolve();raw=source.read_bytes()
    digest=hashlib.sha256(raw).hexdigest();old=samples(raw);refs=assigned(raw)
    used=next(n for n in old if refs.get(n));unused=next(n for n in old if not refs.get(n))
    def run(path,*arguments,ok=True):
        p=subprocess.run([exe,str(path),*map(str,arguments)],capture_output=True,text=True)
        assert (p.returncode==0)==ok,p.stdout+p.stderr
        if ok:assert not p.stderr,p.stderr
        return p.stdout
    results={}
    with tempfile.TemporaryDirectory(prefix='esx-deletion-check-') as tmp:
        folder=Path(tmp);output=folder/'deleted.esx'
        slot=old[used]['slot'];free=old[unused]['slot'];targets=f'{slot},{free},{slot}'
        preview=run(source,'--delete-preview',targets)
        assert 'delete_count=2 ' in preview
        run(source,'--delete',targets,output,ok=False);assert not output.exists()
        for invalid in [f'{slot},999',f'{slot},',f',{slot}',f'{slot},,{free}']:
            run(source,'--delete',invalid,output,'--allow-assigned',ok=False);assert not output.exists()
        run(source,'--delete',targets,source,'--allow-assigned',ok=False)
        run(source,'--delete',targets,output,'--allow-assigned')
        remaining,reclaimed=verify(raw,output.read_bytes(),[used,unused])
        run(output,'--save-copy',folder/'roundtrip.esx')
        assert (folder/'roundtrip.esx').read_bytes()==output.read_bytes()
        results['mono_batch']={'deleted_slots':[slot,free],'survivors_verified':remaining,'storage_reclaimed':reclaimed}
        unassigned_copy=folder/'unassigned.esx';run(source,'--delete',free,unassigned_copy)
        verify(raw,unassigned_copy.read_bytes(),[unused])
        stereo=next((256+n for n in range(128) if 256+n not in old),None)
        assert stereo is not None,'A free stereo slot is required for the integration fixture'
        st_slot=f'{stereo-256:03}S';wav=folder/'stereo.wav'
        with wave.open(str(wav),'wb') as f:
            f.setnchannels(2);f.setsampwidth(2);f.setframerate(48000)
            f.writeframes(struct.pack('<10h',-32768,32767,-1,1,0,0,2345,-3456,30000,-30000))
        base=folder/'stereo-base.esx';run(source,'--import',wav,st_slot,'STEREO',base)
        mixed=folder/'mixed.esx';run(base,'--delete',f'{slot},{st_slot}',mixed,'--allow-assigned')
        remaining,reclaimed=verify(base.read_bytes(),mixed.read_bytes(),[used,stereo])
        results['mixed_batch']={'deleted_slots':[slot,st_slot],'survivors_verified':remaining,'storage_reclaimed':reclaimed}
        all_slots=','.join(s['slot'] for s in samples(base.read_bytes()).values())
        empty=folder/'empty.esx';run(base,'--delete',all_slots,empty,'--allow-assigned')
        verify(base.read_bytes(),empty.read_bytes(),samples(base.read_bytes()).keys())
        assert len(empty.read_bytes())==AUDIO_BASE+16
        reused=folder/'reused.esx';run(empty,'--import',wav,st_slot,'REUSED',reused)
        exported=folder/'reused.wav';run(reused,'--wav',st_slot,exported)
        assert exported.read_bytes()==wav.read_bytes()
    assert hashlib.sha256(source.read_bytes()).hexdigest()==digest
    report={'source_sha256':digest,'source_unchanged':True,'original_samples':len(old),
        'batches':results,'preview_deduplicated':True,'assigned_deletion_requires_consent':True,
        'invalid_batches_create_no_output':True,'source_overwrite_rejected':True,
        'surviving_headers_pcm_padding_flags_and_slots_preserved':True,
        'pattern_song_global_reserved_bytes_unchanged':True,'deleted_mono_slice_data_cleared':True,
        'counters_eof_and_storage_reclamation_verified':True,'all_samples_deleted_and_slot_reimported':True,
        'reopened_save_identical':True}
    if args.report:args.report.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))

if __name__=='__main__':main()

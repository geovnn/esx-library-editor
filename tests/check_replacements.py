#!/usr/bin/env python3
"""Independent replacement integration check on a real ESX; source is read-only."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile
import wave

parser=argparse.ArgumentParser()
parser.add_argument('--inspect',required=True,type=Path)
parser.add_argument('--fixture',required=True,type=Path)
parser.add_argument('--report',type=Path)
args=parser.parse_args()
exe=str(args.inspect.resolve());source=args.fixture.resolve();raw=source.read_bytes()
before_hash=hashlib.sha256(raw).hexdigest()

def run(path,*arguments,ok=True):
    p=subprocess.run([exe,str(path),*map(str,arguments)],capture_output=True,text=True)
    assert (p.returncode==0)==ok,p.stdout+p.stderr
    if ok: assert not p.stderr,p.stderr
    return p

def samples(b):
    result={}
    for base,size,count,ch in [(0x1b0100,40,256,1),(0x1b2900,44,128,2)]:
        for i in range(count):
            h=base+i*size;a,z=struct.unpack_from('>2I',b,h+8)
            if a==0xffffffff or z<=a:continue
            offsets=[(a,z)]
            if ch==2:offsets.append(struct.unpack_from('>2I',b,h+16))
            frames=(z-a-16)//2;pad=2 if frames%2 else 4
            slot=f'{i:03}'+('S' if ch==2 else '')
            result[slot]=dict(header=h,size=size,channels=ch,rate=struct.unpack_from('>I',b,h+(28 if ch==1 else 32))[0],frames=frames,name=b[h:h+8],
                level=b[h+(34 if ch==1 else 38)],planes=[b[0x250000+a+16:0x250000+z] for a,z in offsets],padding=[b[0x250000+z:0x250000+z+pad] for a,z in offsets])
            for k,(a,z) in enumerate(offsets):
                assert struct.unpack_from('>3I',b,0x250000+a)==(0x80007fff,a,z)
                assert b[0x250000+a+12:0x250000+a+16]==bytes([i,0 if ch==1 else k+1,255,255])
    return result

def verify(before,after,target,ch,rate,pcm,folder):
    old=samples(before);new=samples(after)
    assert old.keys()==new.keys()
    for slot,s in old.items():
        n=new[slot]
        if slot!=target:
            for key in ['name','channels','rate','frames','level','planes','padding']:assert n[key]==s[key],(slot,key)
        else:
            assert n['name']==s['name'] and n['level']==s['level']
            assert n['channels']==ch and n['rate']==rate and n['frames']==len(pcm)//(ch*2)
    allowed=bytearray(0x250000)
    allowed[0x1b0028:0x1b002c]=b'\1'*4
    for s in old.values():
        n=8*s['channels'];allowed[s['header']+8:s['header']+8+n]=b'\1'*n
    s=new[target];h=s['header']
    # Only documented fields of the replaced sample and its slice table change.
    a,z=(16,34) if ch==1 else (24,38)
    allowed[h+a:h+z]=b'\1'*(z-a)
    if ch==1:
        allowed[h+36:h+40]=b'\1'*4
        a=0x1b4200+int(target)*2048;allowed[a:a+2048]=b'\1'*2048
        assert after[a:a+2048]==bytes(2048)
        assert struct.unpack_from('>3I',after,h+16)==(0,s['frames']-1,s['frames']-1)
    else:
        allowed[h+40]=1
        assert struct.unpack_from('>2I',after,h+24)==(0,s['frames']-1)
    assert after[h+(36 if ch==1 else 40)]==255
    assert all(a==b or allowed[i] for i,(a,b) in enumerate(zip(before[:0x250000],after[:0x250000]))),'Unexpected non-audio change'
    assert before[0x1b0020:0x1b0028]==after[0x1b0020:0x1b0028]
    end=struct.unpack_from('>I',after,0x1b0028)[0]
    assert len(after)==0x250000+end+16
    assert struct.unpack_from('>4I',after,len(after)-16)==(0x80007fff,end,0x017ffffe,0x00ffffff)
    dest=folder/(target+'-export.wav');run(folder/'result.esx','--wav',target,dest)
    with wave.open(str(dest),'rb') as f:
        assert (f.getnchannels(),f.getsampwidth(),f.getframerate())==(ch,2,rate)
        assert f.readframes(f.getnframes())==pcm
    run(folder/'result.esx','--save-copy',folder/'roundtrip.esx')
    assert (folder/'roundtrip.esx').read_bytes()==after

original=samples(raw)
mono_slot=next(s for s in original if not s.endswith('S'))
stereo_slot=next((f'{i:03}S' for i in range(128) if f'{i:03}S' not in original),None)
mono_pcm=struct.pack('<7h',-32768,-1,0,1,1234,-2345,32767)
stereo_pcm=struct.pack('<18h',-32768,32767,-1,1,0,0,2345,-3456,30000,-30000,11,-22,333,-444,123,-456,1,-1)
with tempfile.TemporaryDirectory(prefix='esx-replacements-') as tmp:
    folder=Path(tmp)
    for name,ch,rate,pcm in [('mono.wav',1,22050,mono_pcm),('stereo.wav',2,48000,stereo_pcm)]:
        with wave.open(str(folder/name),'wb') as f:f.setnchannels(ch);f.setsampwidth(2);f.setframerate(rate);f.writeframes(pcm)
    mono=folder/'mono';mono.mkdir()
    run(source,'--replace',folder/'mono.wav',mono_slot,mono/'result.esx')
    verify(raw,(mono/'result.esx').read_bytes(),mono_slot,1,22050,mono_pcm,mono)
    if stereo_slot is None:stereo_slot=next(s for s in original if s.endswith('S'));baseline=source
    else:
        baseline=folder/'stereo-base.esx';run(source,'--import',folder/'stereo.wav',stereo_slot,'ST-BASE',baseline)
    # Replace stereo with a different rate, frame count and unequal channels.
    replacement=stereo_pcm[:28]
    with wave.open(str(folder/'stereo-new.wav'),'wb') as f:f.setnchannels(2);f.setsampwidth(2);f.setframerate(32000);f.writeframes(replacement)
    stereo=folder/'stereo';stereo.mkdir()
    run(baseline,'--replace',folder/'stereo-new.wav',stereo_slot,stereo/'result.esx')
    verify(baseline.read_bytes(),(stereo/'result.esx').read_bytes(),stereo_slot,2,32000,replacement,stereo)
    run(source,'--replace',folder/'stereo.wav',mono_slot,folder/'invalid.esx',ok=False)
    assert not (folder/'invalid.esx').exists()
    run(baseline,'--replace',folder/'mono.wav',stereo_slot,folder/'invalid-stereo.esx',ok=False)
    assert not (folder/'invalid-stereo.esx').exists()
    run(source,'--replace',folder/'mono.wav',mono_slot,source,ok=False)
assert hashlib.sha256(source.read_bytes()).hexdigest()==before_hash
report=dict(source_sha256=before_hash,source_unchanged=True,original_samples_verified=len(original),unchanged_samples_pcm_padding_headers_verified=len(original)-1,
            mono_replacement_slot=mono_slot,stereo_replacement_slot=stereo_slot,counts_names_levels_and_pattern_references_preserved=True,
            pattern_song_global_and_reserved_sections_unchanged=True,reset_markers_and_slice_table_verified=True,mono_and_stereo_export_match_input=True,
            stereo_channels_and_rate_preserved=True,counts_and_eof_verified=True,reopened_save_identical=True,mismatches_rejected_without_output=True,original_overwrite_rejected=True)
if args.report:args.report.write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps(report,indent=2))

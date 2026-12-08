#!/usr/bin/env python3
"""Independent ESX/WAV integration check; does not modify the supplied ESX."""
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

def run(path,*arguments):
    result=subprocess.run([exe,str(path),*map(str,arguments)],capture_output=True,text=True)
    assert result.returncode==0,result.stdout+result.stderr
    assert not result.stderr,result.stderr
    return result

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
            result[slot]=dict(header=h,size=size,channels=ch,rate=struct.unpack_from('>I',b,h+(28 if ch==1 else 32))[0],
                frames=frames,name=b[h:h+8],offsets=offsets,
                planes=[b[0x250000+a+16:0x250000+z] for a,z in offsets],
                padding=[b[0x250000+z:0x250000+z+pad] for a,z in offsets])
            for k,(a,z) in enumerate(offsets):
                prefix=b[0x250000+a:0x250000+a+16]
                assert struct.unpack_from('>3I',prefix)==(0x80007fff,a,z)
                assert prefix[12:]==bytes([i,0 if ch==1 else k+1,255,255])
    return result

original=samples(raw)
mono_slot=next(f'{i:03}' for i in range(256) if f'{i:03}' not in original)
stereo_slot=next(f'{i:03}S' for i in range(128) if f'{i:03}S' not in original)
mono_pcm=struct.pack('<7h',-32768,-1,0,1,1234,-2345,32767)
stereo_pcm=struct.pack('<10h',-32768,32767,-1,1,0,0,2345,-3456,30000,-30000)
with tempfile.TemporaryDirectory(prefix='esx-imports-') as folder:
    folder=Path(folder)
    for filename,ch,rate,pcm in [('mono.wav',1,44100,mono_pcm),('stereo.wav',2,48000,stereo_pcm)]:
        with wave.open(str(folder/filename),'wb') as out:
            out.setnchannels(ch);out.setsampwidth(2);out.setframerate(rate);out.writeframes(pcm)
    run(source,'--import',folder/'mono.wav',mono_slot,'NEW-MONO',folder/'mono.esx')
    run(folder/'mono.esx','--import',folder/'stereo.wav',stereo_slot,'NEW-ST',folder/'both.esx')
    final=(folder/'both.esx').read_bytes();after=samples(final)
    assert len(after)==len(original)+2
    for slot,old in original.items():
        new=after[slot]
        for key in ['name','channels','rate','frames','planes','padding']:
            assert new[key]==old[key],(slot,key)
    for slot,ch,rate,pcm in [(mono_slot,1,44100,mono_pcm),(stereo_slot,2,48000,stereo_pcm)]:
        run(folder/'both.esx','--wav',slot,folder/(slot+'.wav'))
        with wave.open(str(folder/(slot+'.wav')),'rb') as out:
            assert out.getnchannels()==ch and out.getframerate()==rate and out.getsampwidth()==2
            assert out.readframes(out.getnframes())==pcm
    allowed=bytearray(0x250000)
    allowed[0x1b0020:0x1b002c]=b'\1'*12
    for old in original.values():
        count=8*old['channels'];allowed[old['header']+8:old['header']+8+count]=b'\1'*count
    for slot in [mono_slot,stereo_slot]:
        item=after[slot];allowed[item['header']:item['header']+item['size']]=b'\1'*item['size']
    slice_start=0x1b4200+int(mono_slot)*2048;allowed[slice_start:slice_start+2048]=b'\1'*2048
    assert all(a==b or allowed[i] for i,(a,b) in enumerate(zip(raw[:0x250000],final[:0x250000]))),'Unexpected non-audio section change'
    mono_count,stereo_count,end=struct.unpack_from('>3I',final,0x1b0020)
    assert mono_count==sum(s['channels']==1 for s in after.values())
    assert stereo_count==sum(s['channels']==2 for s in after.values())
    assert len(final)==0x250000+end+16
    assert struct.unpack_from('>4I',final,len(final)-16)==(0x80007fff,end,0x017ffffe,0x00ffffff)
    run(folder/'both.esx','--save-copy',folder/'reopened.esx')
    assert (folder/'reopened.esx').read_bytes()==final

assert hashlib.sha256(source.read_bytes()).hexdigest()==before_hash
report=dict(source_sha256=before_hash,source_unchanged=True,original_samples_verified=len(original),
            original_pcm_and_padding_unchanged=True,patterns_songs_reserved_sections_unchanged=True,
            mono_import_slot=mono_slot,stereo_import_slot=stereo_slot,
            mono_and_stereo_export_match_input=True,counts_and_eof_verified=True,reopened_save_identical=True)
if args.report:args.report.write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps(report,indent=2))

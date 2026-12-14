#!/usr/bin/env python3
"""Exercise the real helper and output device, normally at zero master volume."""
import argparse, json, os, selectors, subprocess, tempfile, time
from pathlib import Path
parser=argparse.ArgumentParser();parser.add_argument('inputs',type=Path);parser.add_argument('--volume',default='0');args=parser.parse_args()
root=Path.cwd();helper=root/'build/bridge/release/esx-emulator-bridge';assets=root/'build/external/NewTribe-SX'
results=[]
def trial(case,index,mode,repeat,finished=False,cancel=False,wrap=False):
 with tempfile.TemporaryDirectory(prefix='esx-bridge-check-') as tmp:
  cmd=[str(helper),'--root',str(assets),'--session',tmp,'--esx',str(args.inputs/(case+'.esx')),'--mode',mode,'--index',str(index),'--loop',str(int(repeat)),'--duration','2' if mode=='pattern' and not repeat else '0','--tube','0','--volume',args.volume]
  with open(root/'build'/f'bridge-{case}-{index}-{int(repeat)}.log','w') as err:
   p=subprocess.Popen(cmd,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=err,text=True,bufsize=1)
   start=time.monotonic(); lines=[]; status=[];cancelled=False
   try:
    sel=selectors.DefaultSelector();sel.register(p.stdout,selectors.EVENT_READ)
    while time.monotonic()-start<65:
     if not sel.select(.2):
      if p.poll() is not None:break
      continue
     line=p.stdout.readline()
     if not line:break
     parts=line.rstrip('\n').split('\t');lines.append(parts);assert parts[:2]==['ESXEMU','1'],line
     if cancel and parts[2]=='LOADING':p.stdin.close();cancelled=True
     assert parts[2]!='ERROR',parts
     if parts[2]=='PLAYING':
      status.append(parts)
      if not finished and len(status)>=5 and not p.stdin.closed:
       if not wrap or any(int(b[4])<int(a[4]) for a,b in zip(status,status[1:])):p.stdin.close()
     if parts[2]=='FINISHED':assert finished
    if not p.stdin.closed:p.stdin.close()
    p.wait(timeout=3)
    assert p.returncode==0,(cmd,p.returncode,lines)
    states=[x[2] for x in lines]
    if cancel:assert cancelled and 'PLAYING' not in states
    else:
     assert 'READY' in states and len(status)>=2,lines
     assert any(int(b[4])>int(a[4]) for a,b in zip(status,status[1:])),status
     assert any(x[7]=='true' for x in status),status # real device callback consumed audio
     if float(args.volume)>0 and case!='factory':assert any(float(x[5])>0 for x in status),status
     if wrap:assert any(int(b[4])<int(a[4]) for a,b in zip(status,status[1:])),status
     if finished:assert 'FINISHED' in states,states
     target=f'S.{index+1:02d}' if mode=='song' else f'{chr(65+index//64)}.{index%64+1:02d}'
     assert any(target in x[3] for x in lines if x[2]=='READY'),(target,lines)
    result={'case':case,'index':index,'mode':mode,'loop':repeat,'cancel':cancel,'wall_s':round(time.monotonic()-start,3),'states':states,'last_status':status[-1] if status else None};results.append(result);print('PASS',case,index,mode,'cancel' if cancel else 'finished' if finished else 'stop',flush=True)
   finally:
    if p.poll() is None:p.kill();p.wait()
trial('dry',0,'pattern',True)
trial('keyboard',0,'pattern',False,finished=True)
trial('song',0,'song',False,finished=True)
trial('factory',64,'pattern',True)
trial('factory',255,'pattern',True)
trial('factory',1,'song',True)
trial('song',0,'song',True,wrap=True)
trial('dry',0,'pattern',True,cancel=True)
(root/'build/bridge-check-results.json').write_text(json.dumps(results,indent=2)+'\n')

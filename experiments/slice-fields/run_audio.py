#!/usr/bin/env python3
import json,subprocess,hashlib,time
from pathlib import Path
root=Path.cwd();engine=root/'build/probe/release/esx-slice-probe';upstream=root/'build/external/NewTribe-SX'
cases=json.loads((root/'build/audio-cases.json').read_text())
for case in cases:
 name=case['id'];result=root/'build/audio'/(name+'.json')
 with (root/'build/audio'/(name+'.log')).open('w') as log:
  subprocess.run([str(engine),str(upstream),case['request'],str(result)],stdout=log,stderr=log,check=True)
 report=json.loads(result.read_text());print(name,'frames',report['frames'],'seconds',round(report['wall_s'],2),flush=True)

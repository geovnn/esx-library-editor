#!/usr/bin/env python3
"""Sequential, offline, release benchmark. Run from the worktree root on macOS."""
import os, subprocess, json, hashlib, platform
from pathlib import Path
ROOT = Path.cwd()
OUT = ROOT / 'build/results'
INPUT = ROOT / 'build/inputs'
EMU = ROOT / 'build/headless/release/esx-headless-bench'
NATIVE = ROOT / 'build/native/native-bench'
env = dict(os.environ, ESX_DIR=str(ROOT / 'build/external/NewTribe-SX/emu-sx'))
OUT.mkdir(parents=True, exist_ok=True)
metadata = {'host':platform.platform(), 'cpu':subprocess.check_output(['sysctl','-n','machdep.cpu.brand_string'],text=True).strip(), 'cores':os.cpu_count(), 'editor_commit':subprocess.check_output(['git','rev-parse','HEAD'],text=True).strip(), 'emulator_commit':'7034dd34115604fee83b7f529910aac5fffccfb6', 'clang':subprocess.check_output(['clang++','--version'],text=True).splitlines()[0], 'rust':subprocess.check_output(['rustc','--version'],text=True).strip(), 'cases':{}, 'seconds':6, 'native_repeats':50, 'trials':3}
for case in ['dry','keyboard','stretch','slice','delay','song','factory']:
    dest=OUT/case; dest.mkdir(exist_ok=True)
    source=INPUT/(case+'.esx')
    metadata['cases'][case]=hashlib.sha256(source.read_bytes()).hexdigest()
    for trial in range(1,4):
        for engine,exe in [('native',NATIVE),('emu',EMU)]:
            prefix=dest/f'{engine}-r{trial}'
            cmd=[str(exe),str(source),'song' if case=='song' else 'pattern',str(prefix)+'.wav',str(prefix)+'.json','6']
            if engine=='native':cmd+=['50']
            with open(str(prefix)+'.log','w') as log:
                subprocess.run(['/usr/bin/time','-lp','-o',str(prefix)+'.time']+cmd,env=env,stdout=log,stderr=log,check=True)
            result=json.loads(Path(str(prefix)+'.json').read_text())
            print(case,trial,engine,'CPU/audio %',round(result['cpu_percent_one_core'],4),'speed',round(result['speed_audio_per_wall'],2),flush=True)
(OUT/'metadata.json').write_text(json.dumps(metadata,indent=2)+'\n')

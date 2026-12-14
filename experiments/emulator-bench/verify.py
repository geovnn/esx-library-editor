#!/usr/bin/env python3
"""Validate complete captures and musical behavior without claiming hardware fidelity."""
import json, wave
from pathlib import Path
import numpy as np
OUT=Path('build/results'); cases=['dry','keyboard','stretch','slice','delay','song','factory'];count=0
for case in cases:
    for engine in ['native','emu']:
        for trial in [1,2,3]:
            prefix=OUT/case/f'{engine}-r{trial}'
            with wave.open(str(prefix)+'.wav') as w:
                assert (w.getframerate(),w.getnchannels(),w.getsampwidth(),w.getnframes())==(44100,2,2,264600),prefix
                a=np.frombuffer(w.readframes(w.getnframes()),'<i2')
            assert np.max(np.abs(a.astype(float)))>0,prefix
            r=json.loads(Path(str(prefix)+'.json').read_text()); assert r['capture_cpu_s']>0 and r['capture_wall_s']>0,prefix
            if engine=='emu':assert r['dsp_aot'] and r['mode']==('song' if case=='song' else 'pattern'),prefix
            count+=1
# Pure keyboard tone: independent expected equal-temperament pitches, FFT estimate.
for engine in ['native','emu']:
    with wave.open(str(OUT/'keyboard'/f'{engine}-r1.wav')) as w:a=np.frombuffer(w.readframes(w.getnframes()),'<i2').reshape(-1,2).mean(axis=1)
    for t,expected in zip([.15,.65,1.15,1.65],[440,440*2**(4/12),440*2**(7/12),880]):
        x=a[int(t*44100):int(t*44100)+8192];x=x-x.mean();spectrum=abs(np.fft.rfft(x*np.hanning(len(x))));index=np.argmax(spectrum[1:])+1
        frequency=index*44100/len(x);assert abs(frequency-expected)<6,(engine,t,frequency,expected)
print(f'PASS: {count} complete stereo captures, non-silent audio, positive timing, DSP AOT, Song selection, 8 keyboard pitch checks.')

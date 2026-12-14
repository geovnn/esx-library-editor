#!/usr/bin/env python3
"""Summarize firmware calls and deterministic, raw DSP audio differentials."""
import csv,hashlib,html,json,platform,statistics,struct,wave
from pathlib import Path
import numpy as np
ROOT=Path.cwd();OUT=ROOT/'build/audio';SR=44100
req=json.loads((ROOT/'build/generate-request.json').read_text());generated=json.loads((ROOT/'build/generate-results.json').read_text());inventory=json.loads((ROOT/'build/inventory.json').read_text())
assert len(req['items'])==len(generated['results'])==638
mismatches=[]
for want,got in zip(req['items'],generated['results']):
    assert (want['sample'],want['slice'])==(got['sample'],got['slice'])
    if want['expected']!=got['fields']:mismatches.append({'sample':want['sample'],'slice_zero_based':want['slice'],'start':want['start'],'input_extent':want['count'],'stored':want['expected'],'regenerated':got['fields']})
# Independently verify the documented Q16 formula against the executed SH code.
fixture=Path(req['fixture']).read_bytes();gain_formula_checks=0
for want,got in zip(req['items'],generated['results']):
    h=0x1b0100+want['sample']*40
    offset=0x250000+struct.unpack_from('>I',fixture,h+8)[0]+16+2*want['start']
    pcm=np.frombuffer(fixture,dtype='>i2',offset=offset,count=want['count']).astype(np.int32)
    loop,end,gain=got['fields'];n=want['count']
    peak_end=int(abs(pcm[n-528:n-264]).max());peak_segment=int(abs(pcm[loop:end]).max())
    assert peak_end*65536//max(peak_end,peak_segment)==gain,(want,got)
    gain_formula_checks+=1
boundaries=json.loads((ROOT/'build/boundary-results.json').read_text())['results']
assert len(boundaries)==9
for item in boundaries:
    n=item['count'];loop,end,gain=item['fields']
    if n<1320:assert [loop,end,gain]==[n,n,65536]
    else:assert 0<=loop<end<n and 0<=gain<=65536

records=[r['record'] for r in inventory['regions']]
producer={'total':len(records),'exact':len(records)-len(mismatches),'mismatches':mismatches,'sliced_samples':inventory['sliced_samples'],'loop_segment_min':min(r[2]-r[1] for r in records),'loop_segment_max':max(r[2]-r[1] for r in records),'gain_q16_min':min(r[3] for r in records),'gain_q16_max':max(r[3] for r in records)}

def read(name):return np.frombuffer((OUT/(name+'.pcm')).read_bytes(),'<i2').reshape(-1,2)
def filtered(a):
    a=a.astype(float)/32768;k=np.r_[1.,-.005*.995**np.arange(4095)];n=1<<(len(a)+len(k)-2).bit_length()
    return np.fft.irfft(np.fft.rfft(a,n,axis=0)*np.fft.rfft(k,n)[:,None],n,axis=0)[:len(a)]
def wav(p,a):
    with wave.open(str(p),'wb') as f:f.setparams((2,2,SR,0,'NONE','not compressed'));f.writeframes(np.rint(np.clip(a,-1,.999969)*32768).astype('<i2').tobytes())
rows=[];cases=json.loads((ROOT/'build/audio-cases.json').read_text());bases={m:read(m+'-base') for m in ['drum','slice','all','keyboard']};checks=0
for case in cases:
    name=case['id'];a=read(name);base=bases[case['mode']];meta=json.loads((OUT/(name+'.json')).read_text())
    assert a.shape==(88200,2) and meta['dsp_aot'] and meta['threaded'] is False;checks+=1
    delta=np.max(abs(a.astype(np.int32)-base.astype(np.int32)),axis=1);changed=np.flatnonzero(delta);significant=np.flatnonzero(delta>=16)
    row={'id':name,'mode':case['mode'],'field':case['changed_field'],'value':case['value'],'input_sha256':case['sha256'],'record':case['record'],'pcm_sha256':hashlib.sha256(a.tobytes()).hexdigest(),'different_frames':len(changed),'first_difference_ms':float(changed[0]/SR*1000) if len(changed) else None,'first_difference_16lsb_ms':float(significant[0]/SR*1000) if len(significant) else None,'max_difference_lsb':int(delta.max())}
    if name.endswith('base-repeat'):assert not len(changed),name;checks+=1
    if case['mode']=='all':assert not len(changed),name;checks+=1
    if case['mode']=='keyboard' and case['changed_field']==12:assert not len(changed),name;checks+=1
    if case['mode'] in ['drum','slice'] and case['changed_field'] in [4,12]:assert len(significant) and significant[0]/SR>.22,name;checks+=1
    if case['mode']=='slice':
        start,loop,end,g=case['record'];v=meta['voice_at_100ms'];A=v['+120'];q=g<<15;g2=q*q>>31;step=0x7fffffff//max(1,end-loop);down=step-(step*g2>>31)
        assert v['+124']==A+2*loop and v['+128']==A+2*end and v['+84']==end+1,(name,v);checks+=1
        assert (v['+112'],v['+116'])==(down,g2),(name,v,down,g2);checks+=1
        row['firmware_voice']={'start_address':A,'loop_address':v['+124'],'end_address':v['+128'],'frames_field':v['+84'],'coefficient_a':v['+112'],'coefficient_b':v['+116']}
    # Listening copies preserve relative levels: common DC filter, no RMS gain matching.
    wav(OUT/(name+'-listen.wav'),filtered(a));wav(OUT/(name+'-raw.wav'),a.astype(float)/32768)
    rows.append(row)
summary={'upstream_commit':'7034dd34115604fee83b7f529910aac5fffccfb6','editor_base':'22454d3','fixture_sha256':inventory['fixture_sha256'],'firmware':{},'host':platform.platform(),'numpy':np.__version__,'producer':producer,'boundaries':boundaries,'audio_cases':rows,'validation_checks':checks,'gain_formula_checks':gain_formula_checks,'boundary_checks':len(boundaries),'hardware_confirmation_of_slice_fields':False,'hardware_context_commit':'6deed44'}
for file in ['ESX0103N.BSS','ESX0102D.BDS','raw/esx1sd_bfs_512k.bin']:
    summary['firmware'][file]=hashlib.sha256((ROOT/'build/external/NewTribe-SX/firmware/factory/sd'/file).read_bytes()).hexdigest()
(ROOT/'build/slice-fields-results.json').write_text(json.dumps(summary,indent=2)+'\n')
with (ROOT/'build/audio-differences.csv').open('w') as f:
    w=csv.writer(f);w.writerow(['case','field','value','different_frames','first_difference_ms','first_16lsb_difference_ms','max_delta_lsb'])
    for r in rows:w.writerow([r['id'],r['field'],r['value'],r['different_frames'],r['first_difference_ms'],r['first_difference_16lsb_ms'],r['max_difference_lsb']])
parts=[]
for mode in ['drum','slice','all','keyboard']:
    items=[]
    for name in ['base','loop-0','loop-6000','gain-0','gain-half','gain-unity','end-4096']:
        stem=mode+'-'+name;items.append(f'<div><b>{html.escape(name)}</b><br><audio controls preload="none" src="audio/{stem}-listen.wav"></audio></div>')
    parts.append(f'<h2>{mode}</h2><div class="clips">'+''.join(items)+'</div>')
page='''<!doctype html><html lang="it"><meta charset="utf-8"><meta name="viewport" content="width=device-width"><title>Studio dei metadati slice</title><style>body{font:16px system-ui;max-width:1100px;margin:36px auto;padding:0 20px;line-height:1.55}.clips{display:flex;flex-wrap:wrap;gap:18px}.clips>div{background:#f1f3f5;padding:12px;border-radius:8px}audio{max-width:280px}code{background:#eee}</style><h1>Campi slice +4 e +12 — firmware stock SD</h1><p>40 catture digitali senza frontend, 2 s stereo a 44,1 kHz. Una sola variabile per file. Le quattro ripetizioni identiche del riferimento producono PCM identico. Nessun cambiamento del renderer.</p><p>Ascolti: stesso filtro DC con coefficiente 0,995, senza pareggiare i livelli. I WAV raw sono disponibili nella stessa directory. Non è stato svolto ascolto soggettivo; i confronti numerici usano il PCM raw. Nessuna conferma dei campi slice su hardware fisico.</p><p>+4 cambia il punto interno usato per la coda; +12 entra in un coefficiente Q16, trasformato dal firmware in controlli Q31. L’effetto di +12 è visibile su Drum e Slice; sul caso Keyboard provato il PCM rimane identico. In modalità All tutti i campi della regione sono ignorati nel caso provato.</p>'''+''.join(parts)+'''<p><a href="slice-fields-results.json">Risultati completi</a> · <a href="audio-differences.csv">Differenze audio CSV</a></p></html>'''
(ROOT/'build/slice-fields-report.html').write_text(page)
print('Producer:',producer);print('Validation:',checks,'checks on',len(rows),'captures;',gain_formula_checks,'peak-ratio checks;',len(boundaries),'boundary checks')
for mode in bases:
    print(mode,[(r['id'].removeprefix(mode+'-'),r['different_frames'],round(r['first_difference_16lsb_ms'],3) if r['first_difference_16lsb_ms'] is not None else None) for r in rows if r['mode']==mode])

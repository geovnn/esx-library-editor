#!/usr/bin/env python3
"""NumPy-only audio comparison; generated WAVs/HTML stay in ignored build/."""
import csv, html, json, statistics, wave
from pathlib import Path
import numpy as np
ROOT=Path.cwd(); OUT=ROOT/'build/results'; SR=44100
CASES=['dry','keyboard','stretch','slice','delay','song','factory']
def read(p):
    with wave.open(str(p)) as w:
        assert (w.getframerate(),w.getnchannels(),w.getsampwidth())==(SR,2,2)
        return np.frombuffer(w.readframes(w.getnframes()),'<i2').reshape(-1,2).astype(float)/32768

def write(p,a):
    with wave.open(str(p),'wb') as w:
        w.setparams((2,2,SR,0,'NONE','not compressed')); w.writeframes(np.rint(np.clip(a,-1,.999969)*32768).astype('<i2').tobytes())

def rms(a):return float(np.sqrt(np.mean(a*a)))
def db(a):return float(20*np.log10(max(a,1e-12)))
def hp(a):
    # Same DC blocker used by upstream audio frontend, applied to BOTH engines.
    k=np.r_[1.,-.005*.995**np.arange(4095)]; n=1<<(len(a)+len(k)-2).bit_length()
    return np.fft.irfft(np.fft.rfft(a,n,axis=0)*np.fft.rfft(k,n)[:,None],n,axis=0)[:len(a)]
def align(a,b):
    x=a.mean(axis=1); y=b.mean(axis=1); n=1<<(len(x)+len(y)-2).bit_length()
    c=np.fft.irfft(np.fft.rfft(y,n)*np.conj(np.fft.rfft(x,n)),n)
    lags=np.arange(-11025,11026); lag=int(lags[np.argmax(c[lags%n])])
    if lag>=0:a,b=a[:len(a)-lag or None],b[lag:]
    else:a,b=a[-lag:],b[:len(b)+lag]
    return a,b,lag

def summary(raw,a):
    return {'dc_l':float(raw[:,0].mean()),'dc_r':float(raw[:,1].mean()),'raw_rms_dbfs':db(rms(raw)),'ac_rms_dbfs':db(rms(a)), 'peak_dbfs':db(float(abs(raw).max())), 'rail_samples':int(np.count_nonzero(abs(raw)>=32767/32768)), 'tail_ac_rms_dbfs':db(rms(a[-44100:]))}

def rss(p):
    for line in p.read_text().splitlines():
        if 'maximum resident set size' in line:return int(line.split()[0])/1048576
    raise ValueError(p)

def svg(a,b,spectrum=False):
    if spectrum:
        n=65536; aa=abs(np.fft.rfft(a[:n].mean(axis=1)*np.hanning(n)));bb=abs(np.fft.rfft(b[:n].mean(axis=1)*np.hanning(n)))
        ix=np.unique(np.geomspace(30*n/SR,20000*n/SR,600).astype(int)); aa=20*np.log10(np.maximum(aa[ix]/max(aa),1e-6)); bb=20*np.log10(np.maximum(bb[ix]/max(bb),1e-6)); xx=np.log10(ix*SR/n); xx=(xx-xx.min())/(xx.max()-xx.min())*900; yy=[-aa*2,-bb*2]; label='Spettro normalizzato 30 Hz–20 kHz; 0…−90 dB'
    else:
        block=max(1,len(a)//900); size=(len(a)//block)*block; aa=np.sqrt(np.mean(a[:size].reshape(-1,block,2)**2,axis=(1,2)));bb=np.sqrt(np.mean(b[:size].reshape(-1,block,2)**2,axis=(1,2)));scale=max(max(aa),max(bb),1e-9);xx=np.linspace(0,900,len(aa));yy=[175-aa/scale*165,175-bb/scale*165];label='Inviluppo RMS, allineato e con livello pareggiato'
    paths=[]
    for y,col in zip(yy,['#047ba7','#ce5625']):
        points=' '.join(f'{x:.1f},{min(180,max(0,v)):.1f}' for x,v in zip(xx,y));paths.append(f'<polyline points="{points}" fill="none" stroke="{col}" stroke-width="1.3"/>')
    return f'<figure><figcaption>{label}</figcaption><svg viewBox="0 0 900 190" role="img" aria-label="{label}">{"".join(paths)}</svg></figure>'
rows=[]; sections=[]
for case in CASES:
    dest=OUT/case; raw_a=read(dest/'native-r1.wav'); raw_b=read(dest/'emu-r1.wav'); a0=hp(raw_a); b0=hp(raw_b)
    a,b,lag=align(a0,b0)
    # Ignore initial DC-blocker startup transient for objective metrics.
    aa=a[2205:];bb=b[2205:]; gain=float(np.sum(aa*bb)/max(np.sum(bb*bb),1e-30)); residual=aa-gain*bb
    corr=float(np.sum(aa*bb)/max(np.sqrt(np.sum(aa*aa)*np.sum(bb*bb)),1e-30)); snr=db(rms(aa)/max(rms(residual),1e-30))
    stats={}
    for engine in ['native','emu']:
        runs=[json.loads((dest/f'{engine}-r{i}.json').read_text()) for i in [1,2,3]]
        values={key:[r[key] for r in runs] for key in ['capture_wall_s','capture_cpu_s','cpu_percent_one_core','speed_audio_per_wall']}
        stats[engine]={key:{'median':statistics.median(v),'min':min(v),'max':max(v)} for key,v in values.items()}
        stats[engine]['peak_rss_mib']=statistics.median(rss(dest/f'{engine}-r{i}.time') for i in [1,2,3])
        setup='boot_wall_s' if engine=='emu' else 'prepare_wall_s'; stats[engine]['setup_wall_s']=statistics.median(r[setup] for r in runs)
    # Listen copies: identical HP, aligned, independent RMS gain, no limiting.
    target=min(.0630957,.95*rms(a)/max(abs(a).max(),1e-30),.95*rms(b)/max(abs(b).max(),1e-30))
    ag=target/max(rms(a),1e-30);bg=target/max(rms(b),1e-30);listen_a=a*ag;listen_b=b*bg
    write(dest/'listen-native.wav',listen_a);write(dest/'listen-emu.wav',listen_b)
    row={'case':case,'lag_ms':lag/SR*1000,'correlation':corr,'matched_residual_snr_db':snr,'ls_gain_emu_to_native':gain,'native':summary(raw_a,a0),'emu':summary(raw_b,b0),'performance':stats,'listen_gain_native':ag,'listen_gain_emu':bg}
    rows.append(row)
    sections.append(f'''<section><h2>{case}</h2><p>Blu: renderer · arancio: emulatore. Ritardo stimato B rispetto ad A: {lag/SR*1000:.2f} ms; correlazione {corr:.3f}; residuo dopo compensazione del guadagno: {snr:.2f} dB SNR.</p><div class="pair"><div>A — Open Electribe<br><audio controls preload="none" src="{case}/listen-native.wav"></audio></div><div>B — NewTribe stock<br><audio controls preload="none" src="{case}/listen-emu.wav"></audio></div></div><p>Copie per ascolto: stesso filtro DC, allineamento e RMS pareggiato; i file originali restano <a href="{case}/native-r1.wav">A raw</a> e <a href="{case}/emu-r1.wav">B raw</a>. Le trasformazioni non rientrano nei tempi misurati.</p>{svg(listen_a,listen_b)}{svg(listen_a,listen_b,True)}<p>RMS filtrato A/B: {row['native']['ac_rms_dbfs']:.1f}/{row['emu']['ac_rms_dbfs']:.1f} dBFS. DC raw L/R emulatore: {row['emu']['dc_l']:.4f}/{row['emu']['dc_r']:.4f} FS. Campioni al limite A/B: {row['native']['rail_samples']}/{row['emu']['rail_samples']}.</p></section>''')
(OUT/'comparison.json').write_text(json.dumps(rows,indent=2)+'\n')
with (OUT/'comparison.csv').open('w') as f:
    writer=csv.writer(f);writer.writerow(['case','native_cpu_percent','emu_cpu_percent','native_speed','emu_speed','native_rss_mib','emu_rss_mib','lag_ms','correlation','residual_snr_db'])
    for r in rows:
        p=r['performance']; writer.writerow([r['case'],p['native']['cpu_percent_one_core']['median'],p['emu']['cpu_percent_one_core']['median'],p['native']['speed_audio_per_wall']['median'],p['emu']['speed_audio_per_wall']['median'],p['native']['peak_rss_mib'],p['emu']['peak_rss_mib'],r['lag_ms'],r['correlation'],r['matched_residual_snr_db']])
trs=''.join(f"<tr><td>{r['case']}</td><td>{r['performance']['native']['cpu_percent_one_core']['median']:.3f}%</td><td>{r['performance']['emu']['cpu_percent_one_core']['median']:.1f}%</td><td>{r['performance']['native']['speed_audio_per_wall']['median']:.0f}×</td><td>{r['performance']['emu']['speed_audio_per_wall']['median']:.2f}×</td><td>{r['performance']['native']['peak_rss_mib']:.0f}/{r['performance']['emu']['peak_rss_mib']:.0f}</td></tr>" for r in rows)
page='''<!doctype html><html lang="it"><meta charset="utf-8"><meta name="viewport" content="width=device-width"><title>Open Electribe / NewTribe — prova separata</title><style>body{font:16px system-ui;max-width:1080px;margin:36px auto;padding:0 20px;color:#21313c;background:#f6f7f8}section{background:white;padding:22px;margin:25px 0;border-radius:12px}h1{font-size:30px}h2{font-size:23px}p{line-height:1.55}.pair{display:flex;gap:40px;flex-wrap:wrap}table{border-collapse:collapse;width:100%;background:white}th,td{text-align:left;padding:10px;border-bottom:1px solid #ddd}svg{width:100%;background:#fafafa}figure{margin:18px 0}figcaption{font-size:13px;color:#51616d}audio{max-width:100%}a{color:#047ba7}</style><h1>Confronto separato dell’emulatore</h1><p>Apple M2 · 44.100 Hz stereo · release · clip di 6 s · mediana di 3 esecuzioni sequenziali. Open Electribe <code>5700e89</code>; NewTribe-SX <code>7034dd3</code>, firmware stock SD, DSP AOT. Dati identici per i due motori.</p><p>La CPU è espressa come secondi CPU / durata audio × 100: 100% equivale a un core medio per il tempo reale. La velocità misura audio prodotto / tempo trascorso. Emulatore completo con due thread SH/DSP contro renderer matematico; I/O, compilazione, boot/preparazione e post-processing di analisi esclusi. La memoria è il picco dell’intero processo, incluso setup.</p><table><thead><tr><th>Caso</th><th>CPU renderer</th><th>CPU emulatore</th><th>Velocità renderer</th><th>Velocità emulatore</th><th>MiB A/B</th></tr></thead><tbody>'''+trs+'''</tbody></table><p>Audio: uscita digitale raw del DSP, senza simulazione delle valvole del frontend. Il raw dell’emulatore contiene un offset DC significativo. Per confrontare i segnali si applica a entrambi lo stesso filtro DC (coefficiente 0,995), poi si stima un allineamento entro ±250 ms. Ascolti con RMS pareggiato; nessun ascolto soggettivo viene dichiarato. Correlazione e residuo sono sensibili alla fase: descrivono differenze, non fedeltà all’hardware. L’allineamento stimato include scansione dei tasti e differenze DSP; non misura la latenza del dispositivo audio.</p><p>Prova offline: non misura dropout su dispositivo audio, latenza interattiva, analogica reale o correttezza dell’emulatore rispetto a una ESX fisica. Pattern factory catturato solo nei primi 6 s; nessuna valutazione di intere librerie. Prestazioni specifiche di questo Mac e dei casi inclusi.</p>'''+''.join(sections)+'''<p><a href="comparison.csv">CSV</a> · <a href="comparison.json">Metriche complete</a> · <a href="metadata.json">Host e hash dei casi</a></p></html>'''
(OUT/'report.html').write_text(page)
print((OUT/'comparison.csv').read_text())

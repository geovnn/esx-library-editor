# Risultati del 14 dicembre 2026

Il firmware stock SD di NewTribe-SX avvia le nostre copie ESX e riproduce tutti e sette i casi su Apple M2. È utilizzabile come banco di confronto separato. I risultati non giustificano ancora la sostituzione del renderer integrato.

Mediana di tre esecuzioni per caso; sei secondi stereo a 44,1 kHz; build release. CPU normalizzata alla durata audio: 100% equivale a un core medio per il tempo reale.

| Caso | CPU renderer | CPU emulatore | Velocità renderer | Velocità emulatore | RSS MiB A/B |
|---|---:|---:|---:|---:|---:|
| dry | 0.063% | 69.8% | 1586× | 2.86× | 26/158 |
| keyboard | 0.105% | 69.8% | 950× | 2.86× | 26/158 |
| stretch | 0.426% | 68.7% | 235× | 2.91× | 26/158 |
| slice | 0.072% | 68.9% | 1395× | 2.91× | 26/158 |
| delay | 0.103% | 68.5% | 967× | 2.92× | 26/158 |
| song | 0.081% | 68.7% | 1231× | 2.91× | 26/160 |
| factory | 0.993% | 71.4% | 101× | 2.80× | 28/153 |

Sul factory il renderer impiega circa 60 ms per produrre 6 s di audio; l’emulatore circa 2,14 s. Il costo CPU è circa 72 volte superiore nel caso factory. Il boot emulato richiede circa 0,95–0,97 s; caricamento e preparazione C++ circa 6–10 ms, esclusa la costruzione del renderer. Non sono tempi di avvio della GUI.

## Audio

- Tastiera: frequenze misurate ~439,91 / 554,35 / 659,28 / 880,03 Hz nell’emulatore; ~439,91 / 554,36 / 659,29 / 880,03 Hz nel renderer. La sequenza e l’intonazione del caso controllato coincidono entro la risoluzione della misura.
- Il caso dry ha impulsi ogni 0,5 s in entrambi i motori. Nella Song si osservano i due pattern con trasposizione +12 e termine dell’audio a circa 4,67 s nel renderer e 4,74 s nella cattura emulata, che include scansione del tasto e coda del filtro DC. Questo non è un errore temporale attribuibile con certezza a uno dei motori.
- Dopo lo stesso filtro DC, il livello RMS dell’emulatore è superiore di circa 3,5 dB nel caso tastiera e di 9 dB nel dry e nel factory. Il volume nominale dei controlli non garantisce guadagni DSP equivalenti.
- Le forme d’onda restano diverse anche dopo allineamento e compensazione del livello: correlazione circa 0,10 dry, 0,44 tastiera, 0,33 stretch, 0,32 slice, 0,08 delay, 0,68 Song e 0,34 factory. Questi valori sono sensibili a fase, inviluppi ed effetti; non sono una graduatoria di qualità.
- Nessun campione al limite PCM nei 14 file raw della prima esecuzione. Il raw emulato contiene offset DC significativo: nel dry circa +0,073/+0,079 FS sui due canali. Il frontend upstream lo filtra già. I raw e le copie filtrate per ascolto restano entrambi disponibili.

## Decisione proposta

Mantenere il renderer C++ come motore principale. Conservare l’emulatore come processo esterno sperimentale per acquisire riferimenti, investigare mapping e confrontare modifiche DSP. Prima di considerarlo un riferimento affidabile, confrontare con registrazioni digitali di una ESX fisica: iniziare da guadagno, inviluppo e filtro dry, poi delay, stretch e slice. La fedeltà dell’emulatore non è dimostrata da questo esperimento; il suo DSP dichiara semplificazioni nella pipeline.

## Verifica e artefatti

- Compilati renderer release, core Rust e driver headless riproducibile.
- Verificate 42 acquisizioni da 264.600 frame stereo e otto frequenze della tastiera; tutti i casi hanno audio e tempi validi, con DSP AOT attivo e Song selezionata dove previsto.
- Eseguito un ulteriore smoke test del driver ricompilato dalla directory versionata. `cargo test` termina senza errori ma i due test richiedono tracce esterne non fornite: non vengono conteggiati come validazione DSP.
- Verificato SHA256 della libreria originale invariato; main resta a `5700e89`, senza modifiche. Nessun intervento sul worktree dell’altro agente.
- `build/results/report.html`: player A/B e grafici; `comparison.csv/json`: metriche; `metadata.json`: versioni e hash; sottodirectory per caso: WAV raw, copie ascolto e log.

Codice e metodologia: [README.md](README.md). Firmware, librerie, registrazioni e dipendenze esterne restano esclusi dai commit. Prova offline: nessuna certificazione di assenza di dropout su dispositivo audio e nessun confronto fisico o giudizio soggettivo di ascolto.

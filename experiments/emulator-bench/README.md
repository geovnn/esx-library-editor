# Prova separata NewTribe-SX

Esperimento locale del 14 dicembre 2026. Non aggiunge un backend all'applicazione.
Il renderer C++ e l'emulatore Rust sono eseguibili separati, senza collegamento tra
le rispettive librerie. Tutto il materiale esterno e gli audio restano in `build/`.

Il riepilogo misurato è in [RESULTS.md](RESULTS.md). Il report navigabile con player
A/B, spettri e inviluppi è `build/results/report.html`, relativo alla radice del worktree.

## Versioni e requisiti

- Open Electribe: `5700e8936d0a795d4bbebf8e22d2ef7a6fce3a25`.
- NewTribe-SX: `7034dd34115604fee83b7f529910aac5fffccfb6`.
- macOS arm64, CMake, Clang C++17, Cargo/Rust, Python con NumPy.
- Una libreria ESX locale utilizzabile per la prova. Per replicare questi numeri:
  SHA256 `754d7cc0cbe88becdaa8f3d5c353f20b104d0d525167bd43d781a0e8dd20a445`.

`prepare.py` scarica file dal commit fissato e ne controlla l'identità tramite
Git blob SHA1. Registra anche dimensioni e SHA256. Scarica firmware stock dal
repository upstream: tali file restano esclusi dal controllo versione di questo
progetto e non sono distribuiti con il renderer. La directory `headless` è un
programma sperimentale separato GPL-2.0-only che usa l'adattatore macchina upstream;
questa indicazione riguarda il driver, non cambia la licenza dell'editor.

## Ripetere

Eseguire dalla radice di questo worktree. Non lanciare contemporaneamente due
istanze dell'emulatore: condividono il file NVRAM della directory sperimentale.
Il driver azzera soltanto tale NVRAM prima di ciascun avvio. Non usa hardware.

```sh
python3 experiments/emulator-bench/prepare.py
cmake -S experiments/emulator-bench -B build/native -DCMAKE_BUILD_TYPE=Release
cmake --build build/native --target native-bench --parallel 3
CARGO_TARGET_DIR="$PWD/build/headless" cargo build --release --locked --manifest-path experiments/emulator-bench/headless/Cargo.toml
mkdir -p build/inputs
build/native/native-bench make /percorso/ESX-Factory-Data.esx build/inputs
python3 experiments/emulator-bench/run.py
python3 experiments/emulator-bench/verify.py
python3 experiments/emulator-bench/analyze.py
open build/results/report.html
```

Il generatore salva esclusivamente copie nella directory di destinazione. Usa
sample sintetici a 44,1 kHz oltre ai sample factory; non occorre esportare dati
utente. `factory.esx` resta identico all'input. Gli altri casi modificano solo
copie della libreria. La Song contiene due pattern, 120/90 BPM e trasposizione
+12 semitoni sul secondo, senza eventi factory.

## Cosa viene misurato

Tre esecuzioni sequenziali per caso e motore, clip di sei secondi stereo a
44.100 Hz. Il C++ renderizza 50 volte lo stesso piano preparato, con un nuovo
renderer per iterazione; il costo della costruzione è registrato separatamente.
La conversione a PCM è inclusa solo nella prima delle 50 iterazioni. Il Rust
avvia il firmware stock SD, usa SH e DSP su due thread e raccoglie PCM i16
direttamente dall'uscita DSP, senza cpal, resampler, valvole simulate o GUI.
Il suo costo include scheduling, adattatore macchina, key scanning e copie
nella callback. Non è un confronto tra due algoritmi DSP equivalenti.

Tempi CPU del processo e wall time sono misurati durante il rendering;
boot/preparazione, scrittura WAV e analisi sono separati. La CPU percentuale è
`CPU secondi / secondi audio * 100`, non il carico durante l'esecuzione accelerata:
69% significa circa 0,69 core medi necessari per produrre audio in tempo reale.
La velocità è `secondi audio / wall secondi`. Il picco RSS di `/usr/bin/time -lp`
include l'intero processo, quindi anche caricamento e preparazione.

L'uscita raw dell'emulatore ha DC significativo. L'analisi conserva i raw e
applica a entrambi i motori lo stesso filtro DC, coefficiente 0,995, già usato
nel frontend upstream. Stima il ritardo tramite cross-correlazione entro ±250 ms.
I primi 50 ms dopo l'allineamento non contribuiscono alle metriche di correlazione
e residuo; il guadagno del residuo è stimato ai minimi quadrati. Le copie
`listen-*` sono filtrate, allineate e pareggiate per RMS, fino a −24 dBFS o meno
per evitare clipping; nessun limiter. Queste trasformazioni non rientrano nei
tempi di benchmark. Correlazione e residuo sono sensibili alla fase e non
misurano qualità percepita o fedeltà all'hardware. Il ritardo stimato comprende
avvio da tastiera e differenze DSP; non misura latenza del dispositivo audio.

`comparison.json` mantiene mediane, minimi/massimi, DC, picchi, RMS, residuo e
RSS. `metadata.json` conserva host, compilatori e hash dei sette input. I file
per singola esecuzione mantengono tempi, log, WAV e risorse del processo.

## Limiti

Prova offline senza dispositivo audio: non certifica dropout, latenza interattiva
né tutte le combinazioni di effetti, motion e Song. Sei secondi del pattern
factory non rappresentano l'intera libreria. Non è stato svolto ascolto soggettivo
né confronto con una ESX fisica. I due test replay/lockstep di upstream ritornano
subito se non sono fornite tracce esterne: `cargo test` termina con successo,
ma non costituisce qui una validazione del DSP. Le verifiche effettive sono le
42 acquisizioni complete e le otto stime indipendenti di frequenza della tastiera.

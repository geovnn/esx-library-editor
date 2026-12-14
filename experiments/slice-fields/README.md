# Ricerca dei campi slice

Esperimento separato dal prodotto. Il renderer interno non viene modificato e
l'app non acquisisce dipendenze dall'emulatore. Risultati e interpretazioni in
[docs/slice-fields.md](../../docs/slice-fields.md).

Sono necessari macOS/Linux con Rust/Cargo, CMake, C++17, Python e NumPy. Le prove
qui documentate sono state eseguite su Apple M2 / macOS 27.0.1. Si usa il firmware
stock SD; nessun dispositivo MIDI/audio reale e nessuna operazione di flash.

## Ripetere

Dalla radice del worktree, con una copia locale della libreria factory:

```sh
python3 experiments/slice-fields/prepare.py
CARGO_TARGET_DIR="$PWD/build/probe" cargo build --release --locked --manifest-path experiments/slice-fields/driver/Cargo.toml
cmake -S experiments/slice-fields -B build/fixtures -DCMAKE_BUILD_TYPE=Release
cmake --build build/fixtures --target slice-fixtures --parallel 3
build/fixtures/slice-fixtures /percorso/ESX-Factory-Data.esx build/inputs
python3 experiments/slice-fields/make_cases.py /percorso/ESX-Factory-Data.esx
build/probe/release/esx-slice-probe "$PWD/build/external/NewTribe-SX" build/generate-request.json build/generate-results.json
python3 experiments/slice-fields/run_audio.py
build/probe/release/esx-slice-probe "$PWD/build/external/NewTribe-SX" build/boundary-request.json build/boundary-results.json
python3 experiments/slice-fields/analyze.py
```

Il riepilogo comprende anche nove chiamate ai limiti della routine, generate
insieme alle altre richieste.

## Provenienza e separazione

NewTribe-SX `7034dd34115604fee83b7f529910aac5fffccfb6`; il preparatore verifica i
Git blob SHA1 e registra SHA256. Firmware e sorgenti upstream rimangono in
`build/`, esclusi dai commit. Il programma Rust di ricerca usa codice GPL-2.0-only
upstream ed è un eseguibile separato con proprio [LICENSE](driver/LICENSE).
Non viene collegato all'editor.

`prepare.py` genera `build/slice-machine.rs` concatenando il modulo macchina
upstream invariato con un `include!` della sonda sperimentale. Le uniche funzioni
aggiunte permettono chiamate controllate al firmware, letture della memoria e
cattura del DSP. Non modifichiamo i sorgenti upstream o i file firmware. L'adattatore upstream
applica già le proprie sostituzioni alla macchina in RAM: azzera una routine di
attesa e sostituisce le operazioni NAND con la propria implementazione virtuale.
Non aggiungiamo patch all'algoritmo delle slice.

La sonda cancella prima di ogni chiamata solo `sd_nvram.bin` sotto la directory
upstream indicata, che deve essere una copia preparata per questa ricerca. Non
usare la directory di un'altra istanza dell'emulatore; eseguire le prove in serie.
Il modulo macchina salva la NVRAM alla distruzione, sempre nella directory di
ricerca. I file ESX di ingresso vengono aperti solo in lettura.

## Metodi

**Generazione dei metadati:** il loader stock inizializza il BFS e la HAL nella
RAM emulata; la sonda carica il payload BSS stock invariato a `0x0C080000` e
chiama il codice SH a `0x0C093198`, con interrupt mascherati, stack e buffer
separati. Il codice ritorna a una sentinella controllata. I record vengono letti
dalla memoria, non calcolati dal renderer o dal C decompilato. Per ogni slice
l'estensione in ingresso arriva all'inizio della successiva; per l'ultima usa
`sample.frames + 1 - slice.start`, secondo il chiamante stock.

**Audio:** boot stock completo; DSP a thread unico per riproducibilità; attesa
fino ad A.01 e 100 ms di audio emulato di assestamento; pressione Play per 100 ms
di tempo DSP; cattura di due secondi stereo i16 a 44,1 kHz. Quattro contesti:
Drum/slice 0, parte Slice, Drum/All, Keyboard C4 con gate di quattro step.
Pattern a 60 BPM, un attacco sul primo step, effetti, motion, swing e accent
disattivati sulla parte, EG Time 127/Gate. Si usa SFX-1, slot 102, prima slice.

Per contesto: riferimento e duplicato identici, tre modifiche a +4, quattro a
+12 e un controllo a +8. Le modifiche sono limitate ai quattro byte di un campo,
con verifica degli offset e hash di ogni file. Il confronto numerico usa PCM raw,
senza allineamento, filtro o guadagno; gli ascolti `*-listen.wav` applicano lo
stesso filtro DC 0,995, senza pareggiare i livelli. Non viene dichiarato ascolto
soggettivo. `build/slice-fields-report.html` offre i player per esplorare i casi.

**Memoria:** per la parte Slice si leggono a 100 ms i puntatori e coefficienti
del controllo voce `0x0C104F98`, confrontandoli con i valori previsti dalla
routine stock. Il watch delle scritture è limitato a 256 eventi ed è soltanto
una diagnostica; non viene usato come traccia completa di tutte le scritture.

`analyze.py` verifica 40 acquisizioni, quattro riferimenti ripetuti identici,
controlli negativi All e Keyboard, istante delle prime differenze e venti
relazioni fra metadati e stato della voce. Il riepilogo contiene 92 verifiche audio, 638 confronti indipendenti della
formula dei picchi Q16 e nove verifiche dei casi di soglia.

Gli artefatti raw, log, librerie e sorgenti di terzi rimangono sotto `build/`.
Lo snapshot numerico versionato è [results-2026-12-14.json](results-2026-12-14.json).

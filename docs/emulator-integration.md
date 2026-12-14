# Anteprima emulata per la libreria interattiva

14 dicembre 2026. La nuova richiesta dell’utente sostituisce la precedente
scelta di usare NewTribe-SX soltanto per ricerca. Obiettivo: libreria ESX
interattiva, con editor di campioni, Pattern e Song e anteprima del documento.

Prima versione su `feature/playback-emulator`, base `3d37a27` (include il
ricalcolo dei metadati slice), con recupero dello spike `fe27fa3`. Main e il
worktree hardware `claude` restano separati.

**Vincolo corrente dell’utente:** mantenere questo lavoro fuori da `main`.
Un altro agente prepara la release senza playback dei Pattern; non modificare
il suo branch/worktree `release`, le build o gli artefatti. Nessun merge o
cherry-pick verso `main`/`release` senza una nuova istruzione dell’utente.

## Provare la build locale

App nel `build/Open Electribe.app` del worktree `interactive-emulator`:

1. Trascinare una libreria ESX nella finestra (oppure passarla all’avvio come argomento).
2. Scegliere **Ascolto → Emulatore ESX-1**.
3. Usare **Play pattern** o **Play Song**, Loop e Stop nei trasporti esistenti.
4. Modificare il documento: dopo 250 ms senza ulteriori cambiamenti l’anteprima
   sincronizza la versione in memoria, compresi Annulla/Ripristina. Step, note
   e gate mantengono il trasporto in corso; le altre modifiche lo fanno ripartire
   dall’inizio, senza riavviare l’emulatore.

L’editor conserva la propria interfaccia e il proprio modello `Document`.
La GUI originale dell’emulatore non viene aperta. Campioni singoli e pulsanti
Ascolta delle parti continuano a usare l’anteprima diretta, con risposta
immediata; il motore selezionato riguarda Pattern e Song. Il renderer interno
rimane disponibile dal menu ed è la selezione iniziale.

**Limite attuale:** parametri, FX/motion, struttura Song, campioni e slice
richiedono una breve pausa e la ripartenza del trasporto. Le voci già avviate
non vengono ricalcolate in tempo reale. Step, note e gate sono continui; non è
ancora editing continuo di tutti i controlli. Non viene mostrato un cursore di
step inventato. Il cambio di
Pattern durante l’ascolto avvia la selezione nuova dall’inizio. Le selezioni
manuali della Song o della posizione la fermano, come nell’editor esistente.

## Sessione e sincronizzazione

`EmulatorPlayer` comunica con `emulator/bridge` attraverso stdin/stdout, senza
shell. Un solo processo possiede macchina emulata e dispositivo audio per finestra.
Il protocollo **v3** distingue `PLAY` da `SYNC`, con richieste numerate e stato
`SYNCED` per gli aggiornamenti continui. Helper v2 incompatibili vengono rifiutati.

- Il firmware viene avviato soltanto al primo Play. Stop silenzia l’uscita e mette
  in pausa la macchina; Play successivi riusano CPU, DSP e dispositivo audio.
- Il confronto fra snapshot serializzati produce scritture dei soli byte diversi
  nelle banche RAM, nel pattern di lavoro e nella NAND virtuale. L’operazione viene
  eseguita sul thread emulazione fra due blocchi CPU, dopo aver atteso il worker
  DSP. Prima di scrivere si verificano firmware SD 01.03, puntatori, layout PCM,
  canali e confini delle slice; un errore di validazione lascia la macchina intatta.
- Step Drum/Slice/Stretch/Accent, note/gate Keyboard e gate Audio In possono
  essere aggiornati durante il playback, senza Stop/Play. Vale anche per pattern
  di una Song: il firmware legge le banche aggiornate quando li usa.
- Parametri, nomi, FX/motion, struttura Song, intestazioni/slice/PCM, importazione
  ed eliminazione usano la stessa sincronizzazione, con Stop e riselezione del
  pattern o della Song per ricostruire i controlli derivati. Riparte il trasporto,
  senza boot del firmware o riapertura del dispositivo.
- Lo snapshot di riferimento avanza soltanto dopo la conferma del worker. Una
  richiesta più recente rimane in attesa; non può perdere una modifica già
  applicata. Stop/EOF e sostituzione delle selezioni restano disponibili.
- La selezione è verificata sul display del firmware, incluso il nome atteso.
  Click persi al cambio modalità e nomi precedenti causano un nuovo tentativo.
- Massimo due copie ESX numerate per sessione e una modifica in attesa in memoria.
  Durante il primo boot esiste anche una copia immutabile `runtime/boot.esx`,
  rimossa quando il caricamento asincrono termina. Il controller attende una
  risposta prima di inviare la successiva richiesta.
- Cambiare backend, aprire un altro documento o chiudere la finestra libera la
  sessione. Il figlio non cooperante viene terminato e i file privati rimossi.

`prepare.py` genera `build/live-machine.rs` da `machine.rs` verificato: aggiunge
una coda e un punto di applicazione sul thread CPU, includendo il nostro modulo
GPL `live_memory.rs`. I file upstream e il core C restano integri. Nessuna
iniezione di istruzioni firmware o modifica dei registri CPU. Le mappe sono
specifiche del firmware stock SD 01.03 fissato; versioni diverse sono rifiutate.

| Dati | Offset ESX | RAM emulata | NAND virtuale (offset) |
| --- | --- | --- | --- |
| Globali | `0x20` | `0x0C2D0020` | `0x2FC020` |
| Pattern (4280 byte) | `0x200` | `0x0C2D0200` | `0x300000`, passo `0x2000` |
| Song e posizioni | `0x130000` | `0x0C400000` | `0x500000` |
| Eventi Song | `0x138400` | `0x0C408400` | `0x510000` |
| Intestazioni e slice | `0x1B0000` | `0x0C480000` | `0x600000` |
| PCM | `0x250000` | `0x0C520000` | `0x700000` |

Il pattern di lavoro (`0x0C0F62BC`), la sua copia (`0x0C0F94E4`) e l’eventuale
cache attiva vengono aggiornati solo nei byte richiesti. Riferimenti firmware:
`0C0955A0/0C0955B0` (copia pattern), `0C0B8F7C` (banca pattern), `0C0B90AE`
(Song), `0C0B930A` (sample/slice), `0C095E36` (PCM), `0C0BC0AA` (pattern attivo).
Sono riscontri sul firmware emulato, senza nuova verifica su ESX fisica.

La copia d’ascolto forza MIDI Clock Internal. Originale, dirty flag, cronologia,
PCM del documento e file caricato restano invariati. Nessun MIDI o audio viene
inviato verso la ESX fisica. Il frontend audio emulato comprende filtro DC,
ricampionamento e simulazione Tube upstream.

## Compilazione riproducibile

Richiede C++17, CMake, wxWidgets e Cargo/Rust. Dalla radice del checkout:

```sh
python3 emulator/prepare.py
CARGO_TARGET_DIR="$PWD/build/bridge" cargo build --release --locked --manifest-path emulator/bridge/Cargo.toml
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DESX_ENABLE_EMULATOR=ON -DESX_BUILD_GUI_TESTS=ON
cmake --build build --parallel 3
open "build/Open Electribe.app"
```

Aggiungere `-DwxWidgets_CONFIG_EXECUTABLE=/percorso/wx-config` se necessario.
`ESX_EMULATOR_HELPER` e `ESX_EMULATOR_ROOT` permettono percorsi diversi.
L’opzione `ESX_ENABLE_EMULATOR` è OFF nelle build standard: in tal caso l’app
si compila e funziona senza Rust, helper e firmware.

`prepare.py` verifica 54 file upstream tramite hash Git e registra SHA256;
commit fissato `7034dd34115604fee83b7f529910aac5fffccfb6`. Il bridge è separato,
GPL-2.0-only, con [licenza](../emulator/bridge/LICENSE). Il processo editor non
collega codice upstream. Firmware e dipendenze scaricate restano in `build/`,
fuori da Git; questa prova locale non prepara una distribuzione del firmware.
Fonte upstream: [NewTribe-SX](https://github.com/vxdy/NewTribe-SX/tree/7034dd34115604fee83b7f529910aac5fffccfb6).

## Verifiche

```sh
ctest --test-dir build --output-on-failure
build/esx-emulator-player-tests "$PWD/build/esx-fake-emulator"
CARGO_TARGET_DIR="$PWD/build/bridge" cargo test --release --locked --manifest-path emulator/bridge/Cargo.toml
build/esx-emulator-fixtures /percorso/factory.esx build/interactive-inputs
python3 tests/check_emulator.py --inputs build/interactive-inputs --factory /percorso/factory.esx
```

L’ultima prova usa il dispositivo audio del Mac a volume zero e cattura il
segnale DSP prima del volume: misura le componenti 440/880 Hz per verificare step,
trasposizione e sostituzione PCM. `--volume 0.03` controlla anche il livello
frontend. Il generatore produce copie controllate e lascia intatto il sorgente.
La cattura è attiva soltanto con `ESX_EMULATOR_CAPTURE` ed è limitata a 180 secondi;
normalmente non scrive audio su disco. Report in `build/interactive-device.json`.
La prova non misura la fedeltà percepita o la latenza end-to-end.

Esiti su Apple M2/macOS 27.0.1:

- Build Release con backend ON e OFF; 14 suite CTest, 5426 controlli.
- 423 controlli UI: 164 Pattern, 64 Song, 50 slice, 85 blocchi, 20 Globali,
  40 forma d’onda. Incluse modifiche Song con trasporto esterno attivo.
- 55 controlli del controller/processo, anche con ASan/UBSan; 15 test Rust,
  di cui 10 del frontend upstream, due di protocollo/coalescenza e tre del
  nuovo adattatore (differenze, classificazione, validazione).
- Dispositivo audio del Mac: stessa sessione per A.01/B.01/D.64, Pattern/Song,
  modifiche, undo/redo simulati, fine/riavvio del trasporto, Stop e richieste
  superate. Un solo processo e **un solo boot** per tutta la prova, callback attiva.
- Segnale DSP: step spenti/ripristinati, note Keyboard trasposte di un’ottava,
  gate e aggiornamenti ravvicinati conservano il contatore del trasporto.
  Conferma di sync in circa 13–30 ms nella prova (esclusi debounce/UI).
  Sostituzione PCM, importazione e successiva eliminazione conservano un solo
  boot; snapshot con span PCM invalido rifiutato, poi Play valido riuscito.
- App completa via UI nativa: nome `LIVEUI` e BPM 121 non salvati ricevuti
  nell’anteprima senza nuovo Play; undo del nome/tempo riporta `dry`/120 e il
  display emulato mostra il nome ripristinato. Stop e chiusura senza residui.
- Song nell’app completa: nome SESSION → LIVEUI, Annulla/Ripristina dal menu
  Modifica con trasporto attivo; dopo Ripristina il display firmware mostra
  LIVEUI/S.01. Ultimo Annulla ripristina il documento, poi Stop. La Song è stata
  aperta da argomento del programma. Nella seconda sessione di prova il pannello
  nativo Apri lasciava il pulsante disabilitato: non è stata modificata la sua
  implementazione e la causa resta da investigare; drag-and-drop e argomento
  del programma seguono percorsi indipendenti.
- Regressione del dispositivo audio per i player C++ Pattern e Song; confronto
  binario indipendente della copia slice; fixture originale invariata.

La prova ASan/UBSan del pannello Song passa disabilitando soltanto
`detect_container_overflow`: la build usa wxWidgets statico non strumentato.
Con quel controllo attivo si riproduce lo stesso errore di annotazione di
`std::vector<int>::assign` anche ricompilando pannello e test dello spike
precedente `51383e2`, nella riga non modificata. Non viene dichiarata una prova
completa delle annotazioni dei contenitori nella GUI. Il controller/processo
passa senza questa esclusione; leak detection è esclusa nei test wx.

Le prove brevi non certificano la fedeltà fisica o l’assenza di dropout su
sessioni lunghe. Restano da sviluppare continuità del trasporto per parametri,
FX/motion, slice e PCM, playhead affidabile, seek e loop Song continuo
(ora riparte con una pausa).
Windows/Linux e confezionamento dell’app non sono stati collaudati in questa tappa.

## Integrazione della cronologia dello spike

Il branch `spike/emulator-backend` (`816efbd`) è stato integrato in
`feature/playback-emulator`. Il suo backend iniziale `fe27fa3` era già presente
come commit equivalente `51383e2`, poi evoluto: la risoluzione dei conflitti
conserva il codice corrente in `emulator/bridge`, il protocollo v3 e tutte le
funzioni di sessione persistente e sincronizzazione. La nota storica di
archiviazione non sostituisce le istruzioni attuali di questo branch.

Recuperati anche sorgenti, misure e istruzioni del confronto offline in
`experiments/emulator-bench/`. Le misure del 14 dicembre sono risultati storici,
non nuove misurazioni; i test dell’integrazione sono riportati separatamente.

Verifiche del merge: build Release completa con `ESX_ENABLE_EMULATOR=ON`,
14/14 suite CTest, 55 controlli del controller/processo e 15 test Rust passati.
Compilati entrambi i programmi del benchmark (C++ e Rust headless); il generatore
ha prodotto copie della fixture e il renderer C++ ha generato un secondo di
Pattern e Song, stereo 16 bit a 44,1 kHz, con audio non nullo. Fixture originale
invariata. Non è stato ripetuto l’intero confronto fra motori. Report locale:
`build/backend-merge-validation.json`, con log `build/backend-merge-*.log`.

# Spike storico (protocollo v1)

Le istruzioni e le misure seguenti descrivono il branch storico
`spike/emulator-backend`. Il bridge è stato spostato e ampliato: per la versione
interattiva e il protocollo v3 seguire [la documentazione corrente](../../docs/emulator-integration.md).
Non usare i comandi v1 con il bridge v3.

La cronologia di `spike/emulator-backend` è stata integrata in
`feature/playback-emulator`. Il backend corrente conserva la sessione persistente
e la sincronizzazione v3; i vecchi bridge e flag v1 non vengono ripristinati.
Per ricostruire lo spike storico usare un checkout separato di `fe27fa3`.
La nota di archiviazione di `816efbd` documenta una decisione poi superata dalla
richiesta dell’utente di sviluppare il playback emulato su questo branch.
I [benchmark iniziali](../emulator-bench/README.md) restano esperimenti separati.

Branch `spike/emulator-backend`, basato su main `5700e89` e sull'esperimento
`research/emulator-benchmark`. Prima integrazione verificata su macOS / Apple M2.

## Usarlo

La build locale è `build/Open Electribe.app`. Avviarla dalla radice del worktree:

```sh
open "build/Open Electribe.app"
```

Aprire una libreria ESX, scegliere **Ascolto → Emulatore stock (spike)** e usare
**Play pattern** o **Play Song** nei trasporti esistenti. **Renderer integrato**
ripristina il motore C++ e ferma il processo esterno. Il menu esiste solo nelle
build dello spike; il renderer C++ rimane la scelta iniziale.

Il Play include le modifiche non salvate. L'avvio mostra uno stato di caricamento
senza bloccare l'interfaccia; il pulsante Stop funziona anche durante il boot.
Lo stato attivo e il tooltip mostrano il nome/slot letto dal display firmware.
Le modifiche o il cambio di pattern fermano il playback: premere di nuovo Play
per caricare il nuovo snapshot. Non viene inventato un cursore di step mentre
la posizione interna del firmware non è disponibile.

## Compilare da un worktree pulito

Richiede CMake, Clang C++17, wxWidgets e Cargo/Rust. NumPy serve solo per rigenerare
i casi di confronto del benchmark precedente. Eseguire dalla radice del worktree:

```sh
python3 experiments/emulator-spike/prepare.py
CARGO_TARGET_DIR="$PWD/build/bridge" cargo build --release --locked --manifest-path experiments/emulator-spike/bridge/Cargo.toml
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DESX_ENABLE_EMULATOR_SPIKE=ON -DESX_BUNDLE_ID=local.openelectribe.editor.emulatorspike
cmake --build build --parallel 3
open "build/Open Electribe.app"
```

Se wxWidgets non è nel percorso standard, aggiungere
`-DwxWidgets_CONFIG_EXECUTABLE=/percorso/wx-config` alla configurazione CMake.
Per altri percorsi di build impostare `ESX_EMULATOR_HELPER` sul binario del bridge
e `ESX_EMULATOR_ROOT` sulla directory degli asset upstream. La GUI verifica le
dipendenze prima dell'avvio e segnala eventuali errori; non scarica nulla.
L'opzione `ESX_ENABLE_EMULATOR_SPIKE` è **OFF** per impostazione predefinita.

`prepare.py` usa NewTribe-SX `7034dd34115604fee83b7f529910aac5fffccfb6`, controlla
l'identità dei 54 file scaricati tramite Git blob SHA1 e registra anche SHA256.
Le dipendenze Cargo del bridge sono fissate dal lockfile. Non si applicano
patch al core, all'adattatore macchina o al frontend audio upstream.

## Confine fra processi

`EmulatorPlayer` nel processo C++ crea una directory privata e serializza una
copia del documento. Il clock di questa copia è impostato su Internal per
l'anteprima locale; documento originale, flag di modifica, undo e file aperto
restano invariati. Avvia il bridge con un vettore di argomenti, senza shell.
I pipe stdin/stdout trasportano solo comandi e stato. L'audio resta nel processo
Rust, che usa l'adattatore macchina stock SD e il frontend cpal upstream, inclusi
filtro DC, ricampionamento e simulazione delle valvole.

Ogni sessione possiede snapshot, copie dei quattro asset firmware necessari e
NVRAM indipendente. Il firmware resta software emulato: nessuna operazione su
hardware o supporti ESX reali. EOF su stdin interrompe il bridge anche se il
parent scompare; un figlio che non risponde viene terminato dopo 750 ms. La GUI
raccoglie i processi terminati e rimuove i soli file temporanei della sessione.
Gli errori audio, di boot, protocollo e uscita inattesa sono visibili nell'editor.

Il bridge è un programma sperimentale separato **GPL-2.0-only**, con il relativo
[LICENSE](bridge/LICENSE). Il processo editor non collega codice dell'emulatore.
Il firmware upstream è escluso dalla GPL del repository e rimane in `build/`,
fuori dai commit. Questo spike non prepara un pacchetto da distribuire.

## Protocollo v1

Il bridge riceve opzioni a coppie: `--root`, `--session`, `--esx`, `--mode`
(`pattern`/`song`), `--index` (zero-based), `--loop` (`0`/`1`), `--duration`
(secondi, solo limite del pattern), `--tube` e `--volume` (0…1).
La directory di sessione deve già esistere ed essere vuota; il bridge vi crea
`runtime/`. Il processo C++ usa un volume master di 0,65.

Ogni riga stdout usa tabulazioni: `ESXEMU`, `1`, stato, messaggio, eventuali
contatori. Stati: `LOADING`, `READY`, `PLAYING`, `FINISHED`, `STOPPED`, `ERROR`.
Nei messaggi `PLAYING` seguono frame DSP dall'avvio della riproduzione, picco
frontend, underrun cumulativi e callback audio attiva. Le diagnostiche vanno su
stderr. `QUIT`, `STOP` o EOF su stdin cancellano la sessione. Le righe di stato
sono sanificate; il lettore C++ limita buffer e lavoro per tick.

## Limiti dello spike

- Ogni Play esegue un nuovo boot e ricarica lo snapshot. Non c'è macchina calda
  riutilizzata né applicazione delle modifiche mentre suona.
- Pattern continuo con Loop; senza Loop il processo si arresta dopo la durata
  calcolata da BPM, beat, lunghezza e Last step, usando i frame DSP prodotti.
  Include la latenza del tasto Play: il bordo finale non è ancora sincronizzato
  con una notifica di fine pattern del firmware.
- Le Song seguono il firmware, inclusi catena, tempo ed eventi. La fine è
  rilevata dal LED Play del firmware. Loop Song riavvia la catena selezionata
  dopo lo stop, con una pausa: non è un loop continuo senza interruzioni.
- Nessun playhead di step/posizione Song affidabile e nessun seek.
- Il campione singolo continua a usare l'ascolto nativo; il backend selezionato
  riguarda i trasporti Pattern e Song.
- Un processo diverso per finestra; nessuna integrazione nella distribuzione
  dell'app. Linux e Windows non sono stati collaudati.
- La fedeltà all'hardware resta da verificare. I risultati del benchmark
  precedente non certificano la correttezza del DSP emulato.

## Verifiche

Esito della prova locale: [VALIDATION.md](VALIDATION.md).

```sh
ctest --test-dir build --output-on-failure
# Richiede ESX_BUILD_GUI_TESTS=ON e una sessione desktop:
build/esx-emulator-player-tests "$PWD/build/esx-fake-emulator"
CARGO_TARGET_DIR="$PWD/build/bridge" cargo test --release --locked --manifest-path experiments/emulator-spike/bridge/Cargo.toml
# Dopo aver generato dry/keyboard/song/factory con native-bench:
python3 experiments/emulator-spike/check_bridge.py /percorso/build/inputs
```

`check_bridge.py` usa il vero dispositivo audio con volume zero di default;
`--volume 0.03` verifica anche un segnale frontend non nullo a volume basso.
Controlla pattern A.01/B.01/D.64, Song 01/02, fine pattern, fine Song,
riavvio del Loop Song e cancellazione durante l'avvio. Gli stati e i contatori
vengono salvati in `build/bridge-check-results.json`.

I test del lettore C++ usano un figlio controllato per verificare snapshot delle
modifiche non salvate, sostituzione rapida, EOF, figlio bloccato, crash, errore
audio simulato, versione incompatibile, fine naturale e distruzione durante il
boot. I test dei pannelli verificano caricamento/riproduzione esterna senza
cursore e ripristino dei controlli alla fine. Le prove su dispositivo restano
brevi smoke test, non una certificazione di assenza di dropout a lungo termine.

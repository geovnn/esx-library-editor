# Anteprima emulata per la libreria interattiva

14 dicembre 2026. La nuova richiesta dell’utente sostituisce la precedente
scelta di usare NewTribe-SX soltanto per ricerca. Obiettivo: libreria ESX
interattiva, con editor di campioni, Pattern e Song e anteprima del documento.

Prima versione su `feature/interactive-emulator`, base `3d37a27` (include il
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
4. Modificare il documento: l’anteprima carica automaticamente la versione
   in memoria dopo 250 ms senza ulteriori cambiamenti e riparte dall’inizio.
   Annulla/Ripristina segue lo stesso percorso.

L’editor conserva la propria interfaccia e il proprio modello `Document`.
La GUI originale dell’emulatore non viene aperta. Campioni singoli e pulsanti
Ascolta delle parti continuano a usare l’anteprima diretta, con risposta
immediata; il motore selezionato riguarda Pattern e Song. Il renderer interno
rimane disponibile dal menu ed è la selezione iniziale.

**Limite attuale:** una modifica del contenuto ESX ricarica il firmware e
interrompe brevemente l’audio; non è ancora una modifica continua al suono della
voce attiva. Non viene mostrato un cursore di step inventato. Il cambio di
Pattern durante l’ascolto avvia la selezione nuova dall’inizio. Le selezioni
manuali della Song o della posizione la fermano, come nell’editor esistente.

## Sessione e sincronizzazione

`EmulatorPlayer` comunica con `emulator/bridge` attraverso stdin/stdout, senza
shell. Il bridge Rust usa le API pubbliche dell’adattatore upstream: nessuna
patch al core, alla macchina o al frontend audio. Un solo processo possiede
macchina emulata e dispositivo audio per finestra dell’editor.

- Stop silenzia l’uscita e mette in pausa la macchina. Il Play successivo sullo
  stesso snapshot riusa il firmware caricato, anche passando da Pattern a Song.
- Un contenuto diverso causa un boot pulito nella stessa sessione/processo,
  con NVRAM privata azzerata. Il confronto riguarda tutti i byte serializzati,
  quindi include audio importato, parametri, slice e modifiche non salvate.
- Ogni richiesta ha un numero crescente. Le risposte di caricamenti o ascolti
  superati non possono fermare la nuova anteprima. Le modifiche ravvicinate
  vengono raggruppate; durante boot/selezione il bridge conserva l’ultima
  richiesta. Stop ed EOF interrompono anche questi passaggi.
- La selezione è verificata sul display del firmware; un comando del selettore
  perso durante il cambio modalità viene ritentato dopo un secondo senza
  progressi. Non si presume che inviare i click equivalga alla selezione riuscita.
- Massimo due copie ESX temporanee per sessione e una modifica in attesa in
  memoria. Il controller attende una risposta prima di inviare la successiva:
  un figlio bloccato non produce una coda illimitata di richieste.
- Cambiare backend, aprire un altro documento o chiudere la finestra libera la
  sessione. Il figlio non cooperante viene terminato; i file privati vengono
  rimossi. Gli errori sono segnalati senza modificare il documento.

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

L’ultima prova usa il dispositivo audio a volume zero; `--volume 0.03` verifica
anche un livello frontend non nullo nei casi sintetici. Il generatore produce
copie controllate e lascia intatto il sorgente. Report locali in `build/`.

Esiti su Apple M2/macOS 27.0.1:

- Build Release con backend ON e OFF; 14 suite CTest, 5426 controlli.
- 423 controlli UI: 164 Pattern, 64 Song, 50 slice, 85 blocchi, 20 Globali,
  40 forma d’onda. Incluse modifiche Song con trasporto esterno attivo.
- 55 controlli del controller/processo, anche con ASan/UBSan; 12 test Rust,
  di cui 10 del frontend upstream e due del protocollo/coalescenza.
- Dispositivo reale: stessa sessione per A.01/B.01/D.64, passaggio Pattern/Song,
  modifiche, undo/redo simulati tramite copie diverse, fine e riavvio, annullamento
  durante boot e sostituzione di una selezione in corso. Contatori boot confermano
  il riuso e il ricaricamento; callback attiva e segnale frontend presenti.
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
sessioni lunghe. Restano da sviluppare sincronizzazione senza boot per gli edit,
playhead affidabile, seek e loop Song continuo (ora riavvio con una pausa).
Windows/Linux e confezionamento dell’app non sono stati collaudati in questa tappa.

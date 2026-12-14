# Passaggio del progetto Open Electribe

Devi proseguire lo sviluppo di Open Electribe, editor per Korg ESX-1.

## Repository e contesto

Repository originale sul Mac:

`/Users/giovanni/Desktop/open-electribe`

- Branch di questo checkout: `feature/playback-emulator` (worktree `interactive-emulator`).
- Versione attuale: **0.7.0 Preview**.

È una ricreazione funzionale dell’editor:
<https://github.com/skratchdot/open-electribe-editor>

Il nostro codice è in C++17 con wxWidgets; su macOS usa anche Objective-C++/AppKit e AVFoundation. L’obiettivo è multipiattaforma con controlli nativi. Non migrare a Electron o a un’interfaccia web.

Prima di intervenire leggi `README.md` e `ROADMAP.md`, controlla `git status` e le istruzioni locali. Lavora su un branch dedicato; se altri agenti lavorano contemporaneamente, usa un checkout e una build separati. Non modificare o scartare il lavoro altrui.

## Isolamento dalla release — istruzione dell’utente

Mantenere tutto il lavoro sperimentale di playback e integrazione emulatore
fuori da `main`. Un altro agente sta preparando una release senza playback
dei Pattern: non modificare `main`, il branch/worktree `release`, le loro build
o gli artefatti della release. Non eseguire merge o cherry-pick verso quei branch.

Questo lavoro continua esclusivamente in `feature/playback-emulator`, nel
worktree `interactive-emulator`, con build proprie. La base include le modifiche
slice di `3d37a27`; anche queste rimangono nel ramo separato. Un’eventuale futura
integrazione richiede una nuova istruzione dell’utente.

## Integrazione dell’emulatore — nuova decisione del 14 dicembre 2026

L’utente ha cambiato decisione e richiesto di provare l’integrazione, mantenendo
come scopo una libreria interattiva. La precedente esclusione del backend è
superata. Sviluppo su `feature/playback-emulator`, base `3d37a27` (include
le ultime slice), recuperando lo spike `fe27fa3`; main resta separato.

La GUI wx e `Document` restano centrali. Backend opzionale per Pattern/Song:
`ESX_ENABLE_EMULATOR`, menu Ascolto → Emulatore ESX-1, helper GPL separato in
`emulator/bridge`, asset fissati e verificati da `emulator/prepare.py`.
Sessione calda fra Play/Stop, macchina in pausa da ferma, nuova copia ESX dopo
250 ms di modifiche raggruppate. Sincronizzazione RAM/NAND sul thread emulazione:
step, note e gate senza fermare il trasporto; altri edit ripartono dall’inizio
senza riavviare firmware o dispositivo audio. Adattatore generato in build da
sorgenti upstream verificati; mappa stock SD 01.03, validazione prima delle scritture.
Campioni singoli immediati e renderer C++ restano disponibili. Protocollo v3
con richieste numerate, ultima richiesta prevalente, Stop/EOF e file privati
limitati. Nessuna GUI hardware aggiunta, nessun accesso alla ESX fisica.

La cronologia di `spike/emulator-backend` (`816efbd`) è stata integrata
in questo branch. Il backend v1 era già stato recuperato come `51383e2`: resta
il codice corrente con protocollo v3, sessione persistente e sincronizzazione.
Recuperati i benchmark storici in `experiments/emulator-bench/`; la vecchia nota
di archiviazione non sostituisce le istruzioni attuali. Verifiche del merge:
14 suite CTest, 55 controlli del controller e 15 test Rust passati, build app e
benchmark riuscite; report in `build/backend-merge-validation.json`.

Uso, architettura, riproduzione, test e limiti:
[docs/emulator-integration.md](docs/emulator-integration.md).
Worktree `/Users/giovanni/orca/workspaces/open-electribe/interactive-emulator`;
app e report nel suo `build/`. Non modificare il lavoro hardware di `claude`.

## Ricerca slice e misure hardware disponibili — 14 dicembre 2026

[Studio dei campi slice](docs/slice-fields.md): +4 punto relativo della coda
ripetuta, +12 rapporto di ampiezza Q16; +8 usato come fine relativa e anche +1
come dimensione nel percorso Slice. Routine stock emulata: 637/638 record factory
identici, un caso PercLP-3 discordante. Quaranta acquisizioni, 92 verifiche e
controlli negativi All/Keyboard; nessuna modifica al codice del prodotto.
Il successivo ricalcolo nell’editor è documentato sotto; l’interpretazione
di +8 come lunghezza resta invariata e richiede una verifica separata.

Il branch `claude`, a `6deed44`, contiene già misure sulla ESX-1 reale con MIDI e
UMC204HD per accordatura, Gate/EG, filtri e mixer. Consultare quelle note prima
di trattare quei comportamenti come ignoti. Non sono state importate modifiche
dall'altro worktree né eseguite nuove prove hardware per lo studio delle slice.

## Funzionalità completate

### Campioni

- Apertura ESX, ricerca e filtri con conteggi.
- Importazione, esportazione WAV, sostituzione, eliminazione singola e multipla, copia/spostamento singoli verso slot liberi.
- Nome modificabile direttamente nel titolo.
- Marker grafici Inizio, Fine e Inizio loop; zoom e navigazione.
- Ascolto/stop cliccando sull’onda, con intervallo, loop e Play level.
- Stretch step e Play level modificabili e salvati nell’ESX.
- Lo stretch non è ancora simulato nell’ascolto.
- Play level: 0 dB attenua l’anteprima di 12 dB rispetto al WAV; +12 dB mantiene il livello originale. PCM ed export restano intatti.

### Pattern: fasi 1, 2 e gestione/clipboard completate

- 256 slot, ricerca nome/slot, filtro per banco A–D.
- Ispettore con nome editabile e BPM 20,0–300,0 con un decimale.
- Parametri del pattern modificabili (byte 10–15 dell’intestazione): lunghezza, beat, last step, swing, roll type, catena FX, scala e nota centrale dell’arpeggiatore. API `setPatternParameter`/`patternParameter`; mappa ricavata dall’editor skratchdot (`PatternImpl.java`) e verificata sul manuale Korg e sui 256 pattern factory.
- Sequencer sotto l’elenco, una riga per parte: menu del campione, ▶ ascolto, ↗ apertura nella scheda Campioni e ⚠ solo quando serve (righe native nel pannello); caselle di stato M/Sw/Acc/Out dei byte 16–23 (ordine TABLE22 della [MIDI Implementation ufficiale Korg](https://github.com/juvation/esx/blob/master/doc/ESX1midiimp.txt), mute in sola lettura nei pattern in modalità Solo) e 16 step di una delle 8 battute (`src/step_grid.hpp`), con clic, trascinamento, tastiera e menu contestuale; battute/step mascherati non modificabili. Editor delle note: nome della nota negli step Keyboard, barra del gate per Keyboard e Audio In, «Nota»/«Gate» accanto al titolo del sequencer per lo step selezionato, Alt+frecce, trasposizione dal menu contestuale. API `patternStep`/`editPatternSteps` (più step in un solo passo di Annulla, via `commitPatternBytes`); gli step Keyboard spenti conservano l’altezza (MSB=1).
- Parametri di suono della riga selezionata nella sezione «Parte» dell’ispettore (TABLE6–TABLE10): API `PartParameter`, `patternPartHasParameter`, `patternPartParameterRange`, `patternPartParameterValid`, `patternPartParameter`/`setPatternPartParameter`; solo i bit del parametro sono scritti (bit riservati conservati; il bit 5 dei flag Audio In è riservato, non Reverse). I cursori scrivono al rilascio o dopo una pausa (un trascinamento = un passo di Annulla; `commit()` scrive un valore in sospeso). Numero di slice di Drum e Keyboard (byte 2): `patternPartHasSlice`, `patternPartSlice` (−1 = All, MSB), `patternPartSliceCount` (byte 37 dell’intestazione mono, `Sample::slices`), `setPatternPartSlice` (richiede un campione Slice assegnato e una slice esistente; All imposta solo l’MSB); voce «Slice» in cima a «Suono».
- Effetti FX1–FX3 nella sezione «Effetti» dell’ispettore (TABLE11, byte 1148–1159; nomi degli Edit da TABLE24): API `EffectParameter`, `patternEffectTypeName`, `patternEffectEditName`, `patternEffectEditText`, `patternEffectParameter`/`setPatternEffectParameter`. Le divisioni BPM Sync (*T24-1) sono ricavate dividendo 0–127 in 14 parti uguali: da verificare sullo strumento.
- Motion sequence: corsia sotto Accent in `StepGrid` (disegno, Alt per cancellare, tastiera, menu contestuale) e menu «Motion sequence mostrata» nella colonna delle parti. API `patternMotions`/`editPatternMotion`, `patternMotionName`, `patternMotionRow`, `patternMotionEffect`, `patternMotionValueText` (TABLE12/TABLE25; numeri di operazione riconosciuti verificati contro i 289 della tabella Korg). Gli step cancellati conservano i 7 bit bassi. Creazione/eliminazione: `patternMotionOperations` (289 numeri registrabili), `addPatternMotion` (inserimento ordinato, riscrittura dei 24 slot, attivazione della Motion della parte o dell’effetto nello stesso commit) e `removePatternMotion` (compattazione, interruttori Motion invariati); pulsanti «+»/«−» accanto al menu della corsia.
- Divisore elenco/sequencer: altezza preferita del sequencer aggiornata solo dai trascinamenti dell’utente (`wxEVT_SPLITTER_SASH_POS_CHANGING`), applicata nei ridimensionamenti con `wxEVT_SPLITTER_SASH_POS_RESIZE`.
- Cambio assegnazione e Off; gestione dei riferimenti mancanti o sconosciuti senza normalizzarli automaticamente.
- Selezioni compatibili Stretch/Slice e indicazioni sulle coppie stereo.
- Ascolto/stop del campione assegnato e apertura nella scheda Campioni.
- L’ascolto non simula i parametri della parte o il pattern completo.
- Clipboard Pattern (copia/taglia/incolla dell’intero blocco da 4280 byte) e ripristino Init.
- Copia, spostamento e scambio Pattern tra i 256 slot con anteprima e aggiornamento dei riferimenti nelle Song attive.
- Clipboard Parti (copia/taglia/incolla tra parti della stessa famiglia: Drum, Keyboard, Stretch, Slice), scambio tra parti compatibili e inizializzazione parte.
- Comandi disponibili nel menu `Pattern`, nel menu `Modifica` (in base al focus) e nei menu contestuali di elenco pattern e righe delle parti.

### Playback dei pattern (prima versione)

- Play/Stop/Loop sopra l’elenco, clock audio e cursore che segue la pagina finché è quella in riproduzione.
- Ascolto continuo: ogni `updateInspector` del pannello rifà `PatternPlayback::prepare` (con riuso del PCM invariato) e `PatternAudioPlayer::update` lo passa al thread audio con una casella atomica; `PatternRenderer::replace` lo scambia senza allocare, dallo stesso step. Lo stop resta per Stop, fine del giro, cambio di libreria, ascolto di campioni/parti. Il fallback wx riparte dall'inizio a ogni modifica.
- `pattern_playback.*`: renderer C++ indipendente dalla UI, Drum/Keyboard, timing frazionario, swing, note/gate/legato, marker/loop, reverse/start point, stereo, choke, Play level, mixer livello/pan/accent approssimati.
- `PatternAudioPlayer` in `audio.hpp`, streaming macOS in `pattern_audio_macos.mm` (AVAudioSourceNode); fallback wx prerenderizzato, solo controllo sintattico.
- Slice singole di Drum/Keyboard dalla tabella delle slice (`Document::sampleSlices`); dissolvenza di 2 ms della voce interrotta da ripartenza o choke.
- Roll (Roll Type 2/3/4 per step, spaziatura con lo swing, ripetizioni Keyboard sempre riattaccate) e Amp EG Gate/EG con EG Time stimato (`ampEgSeconds`); loop ignorato dalle parti Drum.
- Parte Slice (riga 13): `Document::sampleSliceSteps` (byte 39 dell'intestazione mono, dedotto) e `SampleSlice::step` (step più vicino all'inizio); gli eventi portano la regione della slice (`Event::region/start/end`), le voci la propria regione. Modello dedotto dai dati factory (89,6% degli step su una slice); niente rimappaggio per Beat diverso.
- Filtri LPF/HPF/BPF/BPF+ ed EG del filtro: SVF trapezoidale per voce (`PatternRenderer::filter`), curve stimate `filterCutoffHz`/`filterDamping`, EG esponenziale sull'EG Time condiviso.
- Modulazione (LFO Saw/Square/Triangle/S&H ed EG verso Pitch/Cutoff/Amp/Pan, BPM Sync) e glide Keyboard calcolati per campione nella voce (`PatternRenderer::modulation`); curve stimate `modulationHz`, `modulationSyncNotes`, `glideSteps`. EG→Amp letto come accento dell'attacco: da verificare.
- Motion sequence delle parti e dell'Accent: TrigHold e parametri a scatti come varianti della parte per nota (`PatternPlayback::sounds`, `Event::sound`), Smooth come curve per step valutate per campione (`PatternPlayback::curves`, `PatternRenderer::live`). `patternMotionParameter` in `esx.hpp`. Motion degli effetti ignorata finché mancano gli effetti.
- Effetti: `pattern_effects.*` (`PatternEffect`, buffer allocati alla costruzione del renderer, nessuna allocazione nel callback), bus FX1–FX3 e FX Chain nel renderer, `Part::fxSend` (uscita 3/4 esclusa), motion di Edit 1/2 come curve. Tutti i 16 tipi in `PatternEffect`, approssimati.
- Valve Force: cursore «Tube» 0–10 di sessione (`PatternPanel::tubeGain`, `PatternPlayback::tubeGain` 0–1, non salvato nel file). Saturazione asimmetrica stimata `valveForceCurve` con rampa di 20 ms e anti-continua a 10 Hz in `PatternRenderer::valveForce`, solo sul bus L/R dopo gli effetti; `Part::individual` marca le parti 3/4, sommate dopo.
- Parti Stretch (righe 11, 12): `Part::stretch` = frame del campione per frame d'uscita, da Stretch step (`Sample::stretch` + 1 sedicesimi) e tempo; stereo solo su Stretch 1. Time-stretch WSOLA stimato in `PatternRenderer::stretch`/`align`: due grani Hann da 40 ms, ricerca ±10 ms grossolana e fine, buffer `reference_` fisso, nessuna allocazione. Pitch cambia solo l'altezza.
- Non ancora: parte Audio In. Le Song usano lo stesso renderer (vedi sotto). Bus 3/4 incluso nel mix stereo. Dettagli e limiti in README.

### Song

- `SongPanel` (`src/song_panel.hpp`): elenco delle 64 song e ispettore con nome, BPM, Tempo lock, Mute hold, song successiva e posizioni (pattern, trasposizione, eventi per posizione; Inserisci, Elimina, ↑/↓).
- API: `Song` con `tempoLock`, `muteHold`, `nextSong`, `positions` (`SongPosition`: pattern 0–255, `noteOffset` −24…+24, byte con segno); `renameSong` (vuoto = otto spazi), `setSongTempo`, `setSongParameter`, `setSongPosition`, `insertSongPosition`, `removeSongPosition`, `moveSongPosition`, `songPositionEvents`, `songEventProblem`. `songs()` è ricostruito da `rebuildSongs()` a ogni modifica e Annulla.
- Eventi: blocchi consecutivi per song a 0x138400 (8 byte, byte 0 = posizione), nell’ordine delle song e ordinati per posizione/battuta/step nei dati factory (1380 eventi in 4 song). Le modifiche strutturali rinumerano le posizioni, eliminano gli eventi della posizione rimossa, compattano gli eventi delle song successive e azzerano la coda liberata; le posizioni oltre la lunghezza vengono azzerate come nelle song factory. Con un’area eventi non riconosciuta le modifiche strutturali delle song con eventi sono rifiutate.

### Impostazioni globali

- `GlobalPanel` (`src/global_panel.hpp`, scheda Globali, scorrevole): interruttori e menu per TABLE13.
- API: `GlobalParameter` con `globalParameter`/`setGlobalParameter` (canali 1–16 memorizzati 0–15, pitch bend −12…+12 memorizzato +12, flag MIDI nei bit 0–3 del byte 5), `globalDrumNote`/`setGlobalDrumNote` (TABLE27), `globalControlNumber`/`setGlobalControlNumber` con `globalControlNumberValid` (TABLE28), `patternSetPattern`/`setPatternSetPattern` (byte 64–191: 8 gruppi × 16 tasti, ordine non verificato sullo strumento). Byte riservati 1 e 56–63 mai scritti.

## Salvataggio e cronologia

Le modifiche musicali restano in memoria, senza autosalvataggio. Salva copia ESX scrive atomicamente e verifica la rilettura. Il file caricato è protetto dalla sovrascrittura.

Annulla/Ripristina comprende campioni, pattern, song e impostazioni globali, resta disponibile dopo il salvataggio e si perde chiudendo la sessione. I campi pendenti vengono confermati prima di salvare o cambiare scheda.

Su macOS il pannello nel titolo gestisce nome, tag Finder e posizione del file. Questa gestione non salva le modifiche musicali pendenti. Non confondere l’autosalvataggio dei metadati Finder con quello dell’ESX.

Nuova libreria (File › Nuova libreria…, `wxID_NEW`): `Document::blank(LibraryFormat)` in `src/new_library.cpp` genera il file vuoto ESX-1 o ESX-1SD (firme di modello, 256 Init via `resetPattern`, 64 song vuote, globali predefiniti, area audio vuota); `Document::format()` legge la firma. L'app scrive con `saveCopy` senza sostituire file esistenti, poi apre il file. Test: `tests/new_library_tests.cpp`. Caricamento sulla ESX-1 non verificato.

Appunti dei campioni implementati (Copia/Taglia/Incolla, anche fra librerie), insieme a copia/spostamento multipli e scambio. Vedi la sezione dedicata in `ROADMAP.md`.

## File principali

- `src/esx.*` e `src/pattern_transfer.cpp`: modello, parsing, serializzazione, cronologia, Pattern, clipboard e trasferimenti Pattern/Parti con riferimenti Song.
- `src/pattern_panel.hpp`: interfaccia del tab Pattern.
- `src/song_panel.hpp`: interfaccia del tab Song.
- `src/global_panel.hpp`: interfaccia del tab Globali.
- `src/step_grid.hpp`: griglia degli step del pattern.
- `src/app.cpp`: integrazione, menu, schede e ascolto.
- `src/wave_view.hpp` e `src/waveform.hpp`: forma d’onda e navigazione.
- `src/sample_*.cpp`: operazioni e parametri dei campioni.
- `src/file_save.cpp`: salvataggio atomico e protezione dell’originale.
- `src/new_library.cpp`: libreria vuota ESX-1/ESX-1SD e riconoscimento del modello.
- `src/audio_macos.mm` e `src/audio_wx.cpp`: backend audio.
- `tests/pattern_tests.cpp`: test del motore Pattern.
- `tests/pattern_panel_tests.cpp`: test nativi del pannello.

## Verifiche

Passati **5426 controlli in 14 suite CTest**, inclusi 3989 Pattern/Song/Globali, 255 playback, 122 blocchi di step, 356 slice, 67 playback Song e 33 nuova libreria; **412 controlli nativi UI** (160 Pattern, 85 blocchi di step, 50 slice, 57 Song, 20 Globali, 40 forma d’onda). Nuovo test nativo del dispositivo audio per avvio/clock/loop/stop/fine/riavvio, sette verificatori binari su fixture, test ASan/UBSan del playback. Vedere l’ultima sezione di ROADMAP per gli esiti e i limiti delle prove.

La copia ESX prodotta dal pannello e lo spostamento `C.01 → D.64` con aggiornamento delle Song su `ESX-Factory-Data.esx` sono stati confrontati integralmente byte per byte: sono cambiati soltanto i campi/slot previsti e le relative posizioni nelle Song attive. PCM, sequenze, effetti, motion sequence e dati riservati invariati.

Sul Mac, workspace di build e artefatti:

`/Users/giovanni/Documents/Codex/2026-12-07/vo`

In quel workspace:

- `work/esx-v05-build` è la build attuale 0.7, nonostante il nome.
- `work/wx-build/wx-config` è il wx-config locale, wxWidgets 3.3.4.
- `work/fixtures/ESX-Factory-Data.esx` è la fixture da usare in lettura.
- `work/ui-pattern-panel` contiene copia ESX e verifica binaria.
- `outputs` contiene app, launcher, ZIP e report `open-electribe-v07-verifica.json`.

Build standard: seguire `README.md`.

Per testare soltanto il motore:

```sh
cmake -S . -B build-agent -DESX_BUILD_GUI=OFF
cmake --build build-agent --parallel
ctest --test-dir build-agent --output-on-failure
```

I test nativi facoltativi richiedono `ESX_BUILD_GUI_TESTS=ON`, una sessione desktop e la fixture factory verificata.

## Vincoli importanti

- Non modificare mai l’ESX originale dell’utente.
- Conservare byte sconosciuti, dati riservati e valori esistenti.
- Testare salvataggio, riapertura, cronologia e operazioni miste.
- La finestra deve restare utilizzabile a 760×520.
- Conservare le scelte UI già concordate: azioni nei menu, titolo campione editabile, memoria nel footer a sinistra, conteggi dei campioni nel filtro.
- Il collaudo fisico ESX-1 è rimandato e non blocca lo sviluppo.
- L’utente ha esplicitamente sospeso le prove nelle VM Windows/Kali: non riprenderle senza una nuova richiesta.
- Non dichiarare collaudi manuali, audio o hardware non effettuati.

## Backlog da valutare con l’utente

- Validare la fedeltà di DSP e playback Song rispetto alla ESX-1; Audio In ancora escluso.
- Simulazione dello stretch nell’ascolto.

Il backlog descrive possibilità future: non è un ordine di implementarle tutte. Prosegui sull’attività concordata con l’utente, documenta i cambiamenti e distingui sempre verifiche eseguite e verifiche ancora pendenti.

## Blocchi di step integrati in main

Integrato in `main` insieme allo stretch di `06be303`. Sviluppato su `feature/step-blocks`, base `3a55954`, worktree `/Users/giovanni/orca/workspaces/open-electribe/step-blocks`. Nuovo motore `src/step_block.cpp` con snapshot rettangolari di stato/nota/gate, compatibilità delle righe, rispetto di Length/Last step e cronologia atomica. `StepGrid` gestisce selezione e clipboard interne persistenti; `PatternPanel` applica le modifiche; `Editor` instrada Modifica secondo il focus. Nuovi test `step_block_tests.cpp` e `step_block_panel_tests.cpp`. I comandi e i vincoli sono descritti nell’ultima sezione di README e ROADMAP. Lo sviluppo ha usato una build separata da quella del timestretch. Non include la motion sequence nei blocchi.

## Editor slice integrato in main

Prima versione sviluppata su `feature/slice-editor`, base `10aa420`, worktree `/Users/giovanni/orca/workspaces/open-electribe/slice-editor`, commit `afddd02`; integrata in `main`. `src/sample_slices.cpp` gestisce override di tabella/intestazione, confini, split/merge, creazione manuale, durata e rimappatura dei riferimenti Drum/Keyboard nella stessa cronologia. `src/slice_panel.hpp` integra lista, regioni di `WaveView`, ascolto singolo, dialogo riferimenti e undo/redo limitati all’apertura corrente; dopo la chiusura rimane la cronologia comune. Accesso da Modifica → Modifica slice o tasto destro su un campione mono. Build corrente di main in `/Users/giovanni/StudioProjects/open-electribe/build/`; report e build con sanitizzatori dello sviluppo restano nel worktree delle slice (`build/` e `build-sanitize/`). Dettagli e limiti del formato in README e nell’ultima sezione ROADMAP; la gestione iniziale dei word opachi è stata sostituita dal ricalcolo documentato sotto; compatibilità fisica ancora da verificare. Test nuovi: `slice_tests.cpp`, `slice_panel_tests.cpp`, `check_slices.py` (quest’ultimo confronta la copia prodotta dal test nativo sulla fixture factory).

## Playback Song integrato in main

Prima versione sviluppata su `feature/song-playback`, base `84e7fb9`, worktree `/Users/giovanni/orca/workspaces/open-electribe/song-playback`, commit `633e85c`; integrata in `main`. `src/song_playback.*` prepara posizioni, catene anche cicliche e istantanee ai confini degli eventi; `PatternPlayback::Options` applica tempo, mute, trasposizione, note e controlli senza modificare il documento. `PatternRenderer::transition` usa dati immutabili condivisi senza allocare nel callback, conserva voci e code FX e ridimensiona i gate al cambio tempo. Streaming in `song_audio_macos.mm`, fallback prerenderizzato in `song_audio_wx.cpp` (max 10 minuti). Play/Stop/Loop e cursore in SongPanel; modifiche e altri ascolti fermano la Song. Test aggiunti: `song_playback_tests.cpp` e `song_audio_tests.cpp`; estesi i test nativi Song e quelli del playback (EQ stabile sotto Nyquist). Dettagli, prove e limiti del formato nell’ultima sezione ROADMAP e in README. Build di main in `/Users/giovanni/StudioProjects/open-electribe/build/`; report e build di sviluppo con sanitizzatori restano nel worktree dedicato.

## Ricalcolo metadati slice — 14 dicembre 2026

Branch `feature/slice-tail-metadata`, base `bdbd68d`, worktree
`/Users/giovanni/orca/workspaces/open-electribe/slice-tail`, build separata `build/`.
`Document::recalculateSliceTail` ricalcola +4 e +12 su split (entrambe le metà),
merge, modifica effettiva dei confini e prima creazione. Mantiene esattamente
S/lunghezza dell’API; omette la ricerca stock della fine e usa il picco degli
ultimi 264 frame selezionati come riferimento Q16. Sotto 1320 frame: L=N,
G=65536; silenzio completo: G=65536. Nessuna normalizzazione delle regioni
invariate o della sola durata in step. Dati non coinvolti, record inutilizzati,
PCM, riferimenti All/pendenti e storia atomica sono conservati.

Regole e limiti in [docs/slice-fields.md](docs/slice-fields.md#ricalcolo-nelleditor-con-confini-fissi).
Non è un’implementazione dell’intero produttore firmware; nessun emulatore
integrato e nessuna nuova conferma hardware. Il renderer resta one-shot.
Worktree `claude` e strumento fisico non modificati.

Verifiche Release: 5426 controlli / 14 suite CTest (356 slice), 1067 controlli
slice con fixture e salvataggio/riapertura, 412 UI, confronto binario indipendente
della copia slice aggiornato e sette verificatori preesistenti; test del dispositivo
audio Pattern/Song e avvio completo in locale C. Fixture invariata. Esiti e
limiti nell’ultima sezione di ROADMAP. Le 14 suite e la prova factory
con salvataggio/riapertura passano anche con ASan/UBSan.

## Verifica integrazione interattiva

Build backend ON/OFF, 14 suite CTest (5426), 423 UI, 55 controller/processo
anche ASan/UBSan, 15 test Rust; stessa sessione su dispositivo per selezioni,
modifiche, fine e riavvio, Stop durante boot. App completa provata su nome/BPM
non salvati, aggiornamento automatico, undo, Stop e chiusura. Per i sanitizzatori
GUI leggere la nota sulle annotazioni dei contenitori e il confronto con lo
spike precedente in `docs/emulator-integration.md`. Nessuna conferma hardware.

Verificato anche Annulla/Ripristina dal menu nell’app completa durante playback
Song (SESSION → LIVEUI e ritorno), con trasporto attivo. Nella seconda sessione
il pannello nativo Apri teneva il pulsante disabilitato: prova eseguita caricando
l’ESX da argomento del programma. File picker non modificato; limite da investigare,
annotato nella documentazione dell’integrazione.

## Sincronizzazione senza nuovo boot — 14 dicembre 2026

Nuovo `emulator/bridge/src/live_memory.rs`, incluso dal `machine.rs` generato
in `build/` da `prepare.py`; upstream verificato e core C non modificati.
Un solo boot per sessione anche per modifiche non salvate, undo/redo, import,
delete e sostituzione PCM. Step, note e gate continui; parametri/FX/motion,
struttura Song e sample/slice ripartono con breve pausa per ricaricare lo stato
derivato. Protocollo v3 (`SYNC`/`SYNCED`); aggiornamento dello snapshot base solo
dopo conferma, validazione completa prima delle scritture sul thread emulazione.
Test audio digitale con componenti 440/880 Hz, contatore trasporto continuo,
richieste ravvicinate e rifiuto PCM invalido; report `build/interactive-device.json`.
Build Release ON/OFF, 14 suite CTest (5426), 423 UI, 55 controller/processo
anche ASan/UBSan, 15 Rust, audio nativo Pattern/Song e copia slice indipendente.
Tutto rimane su `feature/playback-emulator`: **nessun merge in main/release**.

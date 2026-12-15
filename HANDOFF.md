# Passaggio del progetto Open Electribe

Devi proseguire lo sviluppo di Open Electribe, editor per Korg ESX-1.

## Repository e contesto

Repository originale sul Mac:

`/Users/giovanni/Desktop/open-electribe`

- Branch: `main` (il playback è nato su `feature/pattern-playback`, base `a472ec7`).
- Versione attuale: **0.7.0 Preview**.

È una ricreazione funzionale dell’editor:
<https://github.com/skratchdot/open-electribe-editor>

Il nostro codice è in C++17 con wxWidgets; su macOS usa anche Objective-C++/AppKit e AVFoundation. L’obiettivo è multipiattaforma con controlli nativi. Non migrare a Electron o a un’interfaccia web.

Prima di intervenire leggi `README.md` e `ROADMAP.md`, controlla `git status` e le istruzioni locali. Lavora su un branch dedicato; se altri agenti lavorano contemporaneamente, usa un checkout e una build separati. Non modificare o scartare il lavoro altrui.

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
- `pattern_playback.*`: renderer C++ indipendente dalla UI, Drum/Keyboard, timing frazionario, swing, note/gate/legato, marker/loop, reverse/start point, stereo, choke, Play level, mixer livello/pan/accent misurati sulla ESX-1 (`partLevelGain`, `accentGain`, `panGains`).
- Intonazione del campione (misurata sulla ESX-1 il 14 dicembre 2026): `Sample::tune` (centesimi, byte 32–33 dell'intestazione mono, 36–37 stereo) e `Sample::playbackRate()` = 44100 × 2^(tune/1200), oppure la frequenza esatta se l'intonazione la ripete al centesimo (campioni importati, 170 campioni Drum di fabbrica). `Part::tuning` è il rapporto con la frequenza del campione e vale per tutte le parti. L'anteprima del campione non la applica.
- Filtro delle parti (misurato sulla ESX-1 il 14 dicembre 2026): `filterCoefficients(cutoff, resonance)` dà coefficiente f, smorzamento q e guadagno d'ingresso di un filtro di Chamberlin a 44,1 kHz (f = 7,667·10⁻⁵ × Cutoff², al massimo 1,0177, per 1 + 0,7736 × Resonance/127; q = (1,8212 − 0,7978 f₀) × (1 − Resonance/127)^2,0982, almeno 0,012; guadagno 1 − 0,7803 × Resonance/127). `PatternRenderer::filter()` riporta f alla frequenza di ascolto e limita q per la stabilità. Gli effetti LPF/HPF usano ancora le curve stimate.
- Amp EG misurato sulla ESX-1 (14 dicembre 2026): con Gate le Keyboard durano il gate (EG Time ignorato), le altre parti si fermano dopo `gateEgSeconds` = 16 ms × (EG Time + 1), 127 = nessun taglio (`Part::holdFrames`, anche dalle curve di motion). Con EG la fine del gate non chiude la nota. `ampEgSeconds` (Keyboard su EG, decadimento esponenziale) è una tabella di velocità in dB/s misurate a 19 valori di EG Time, interpolata in scala logaritmica. Le parti senza gate su EG tengono il livello per un quarto di `gateEgSeconds` e poi scendono in linea retta a zero (misurato su Drum a EG Time 48 e 80). L'EG del filtro ha la sua durata `filterEgSeconds` (vedi sotto).
- `PatternAudioPlayer` in `audio.hpp`, streaming macOS in `pattern_audio_macos.mm` (AVAudioSourceNode); fallback wx prerenderizzato, solo controllo sintattico.
- Slice singole di Drum/Keyboard dalla tabella delle slice (`Document::sampleSlices`); dissolvenza di 2 ms della voce interrotta da ripartenza o choke.
- Roll (Roll Type 2/3/4 per step, spaziatura con lo swing, ripetizioni Keyboard sempre riattaccate) e Amp EG Gate/EG con EG Time stimato (`ampEgSeconds`); loop ignorato dalle parti Drum.
- Parte Slice (riga 13): `Document::sampleSliceSteps` (byte 39 dell'intestazione mono, dedotto) e `SampleSlice::step` (step più vicino all'inizio); gli eventi portano la regione della slice (`Event::region/start/end`), le voci la propria regione. Modello dedotto dai dati factory (89,6% degli step su una slice); niente rimappaggio per Beat diverso.
- EG del filtro misurato sulla ESX-1 (14 dicembre 2026): `filterEgOffset(EG Int)` = 107,8 × (EG Int/63)³ unità di Cutoff sommate al knob. Lo spostamento resta pieno 6 ms, poi scende esponenzialmente a 1/1000 in `filterEgSeconds(EG Time)` (`Part::filterEgFrames`, anche dalla motion di EG Time). `filterEgSeconds` è uguale ad `ampEgSeconds` da 32 a 126; sotto 32 usa velocità proprie misurate a 8, 16 e 24; a 127 scende di 0,14 al secondo.
- Modulazione (LFO Saw/Square/Triangle/S&H ed EG verso Pitch/Cutoff/Amp/Pan, BPM Sync) e glide Keyboard calcolati per campione nella voce (`PatternRenderer::modulation`); curve stimate `modulationHz`, `modulationSyncNotes`, `glideSteps`. EG→Amp letto come accento dell'attacco: da verificare.
- Motion sequence delle parti e dell'Accent: TrigHold e parametri a scatti come varianti della parte per nota (`PatternPlayback::sounds`, `Event::sound`), Smooth come curve per step valutate per campione (`PatternPlayback::curves`, `PatternRenderer::live`). `patternMotionParameter` in `esx.hpp`. Motion degli effetti ignorata finché mancano gli effetti.
- Effetti: `pattern_effects.*` (`PatternEffect`, buffer allocati alla costruzione del renderer, nessuna allocazione nel callback), bus FX1–FX3 e FX Chain nel renderer, `Part::fxSend` (uscita 3/4 esclusa), motion di Edit 1/2 come curve. Tutti i 16 tipi in `PatternEffect`, approssimati.
- Valve Force: cursore «Tube» 0–10 di sessione (`PatternPanel::tubeGain`, `PatternPlayback::tubeGain` 0–1, non salvato nel file). Saturazione asimmetrica stimata `valveForceCurve` con rampa di 20 ms e anti-continua a 10 Hz in `PatternRenderer::valveForce`, solo sul bus L/R dopo gli effetti; `Part::individual` marca le parti 3/4, sommate dopo.
- Parti Stretch (righe 11, 12): `Part::stretch` = frame del campione per frame d'uscita, da Stretch step (`Sample::stretch` + 1 sedicesimi) e tempo; stereo solo su Stretch 1. Time-stretch WSOLA stimato in `PatternRenderer::stretch`/`align`: due grani Hann da 40 ms, ricerca ±10 ms grossolana e fine, buffer `reference_` fisso, nessuna allocazione. Pitch cambia solo l'altezza.
- Non ancora: parte Audio In, Song. Bus 3/4 incluso nel mix stereo. Dettagli e limiti in README.

### Song

- `SongPanel` (`src/song_panel.hpp`): elenco delle 64 song e ispettore con nome, BPM, Tempo lock, Mute hold, song successiva e posizioni (pattern, trasposizione, eventi per posizione; Inserisci, Elimina, ↑/↓).
- API: `Song` con `tempoLock`, `muteHold`, `nextSong`, `positions` (`SongPosition`: pattern 0–255, `noteOffset` −24…+24, byte con segno); `renameSong` (vuoto = otto spazi), `setSongTempo`, `setSongParameter`, `setSongPosition`, `insertSongPosition`, `removeSongPosition`, `moveSongPosition`, `songPositionEvents`, `songEventProblem`. `songs()` è ricostruito da `rebuildSongs()` a ogni modifica e Annulla.
- Eventi: blocchi consecutivi per song a 0x138400 (8 byte, byte 0 = posizione), nell’ordine delle song e ordinati per posizione/battuta/step nei dati factory (1380 eventi in 4 song). Le modifiche strutturali rinumerano le posizioni, eliminano gli eventi della posizione rimossa, compattano gli eventi delle song successive e azzerano la coda liberata; le posizioni oltre la lunghezza vengono azzerate come nelle song factory. Con un’area eventi non riconosciuta le modifiche strutturali delle song con eventi sono rifiutate.

### Impostazioni globali

- `GlobalPanel` (`src/global_panel.hpp`, scheda Globali, scorrevole): interruttori e menu per TABLE13.
- API: `GlobalParameter` con `globalParameter`/`setGlobalParameter` (canali 1–16 memorizzati 0–15, pitch bend −12…+12 memorizzato +12, flag MIDI nei bit 0–3 del byte 5), `globalDrumNote`/`setGlobalDrumNote` (TABLE27), `globalControlNumber`/`setGlobalControlNumber` con `globalControlNumberValid` (TABLE28), `patternSetPattern`/`setPatternSetPattern` (byte 64–191: 8 gruppi × 16 tasti, ordine non verificato sullo strumento). Byte riservati 1 e 56–63 mai scritti.

### Strumento di prova hardware (non fa parte dell'app)

Per i test con una ESX-1 vera, decisi con l'utente il 13 dicembre 2026: il MIDI **non** diventa una funzione dell'app. `esx-hw` è uno strumento da riga di comando solo macOS (CoreMIDI), compilato solo con `-DESX_BUILD_HW_TOOL=ON`. Piano in quattro fasi e stato nell'ultima sezione di ROADMAP.

- `tools/hardware/sysex.*` (libreria `esx_sysex`, compilata sempre ma non collegata all'app): messaggi esclusivi della MIDI Implementation 1.1, impacchettamento 7→8 byte (NOTE2), richieste, dump, risposta di identità, dimensioni attese, estrazione dal file .esx delle stesse aree (globali 0x20, banchi da 0x200, song 0x130000 più gli eventi in uso da 0x138400), confronto byte per byte e ricomposizione dei messaggi da un flusso con byte real-time.
- `tools/hardware/midi_macos.cpp`: porte CoreMIDI reali o virtuali. Verso un'interfaccia reale invia pacchetti da 256 byte a 2800 byte/s; non usa `MIDISendSysex`, che nella prova con porte virtuali faceva perdere le risposte.
- `tools/hardware/esx_hw.cpp`: comandi `ports`, `inquiry`, `backup` (cartella sempre nuova, `.syx` come ricevuti, `.bin` decodificati, `manifest.txt` scritto per ultimo), `compare` (file .esx o copia, differenze per pattern e parte), `current-pattern` (sola lettura: salva il pattern in modifica e lo cerca tra i pattern di una libreria), `send-pattern` (solo pattern in modifica, richiede una copia completa di meno di 24 ore, rilegge e confronta), `emulate` (ESX-1 finta su porte virtuali da un file .esx) e `selftest`.
- Lo strumento non invia mai richieste di scrittura né dump di banchi, song o globali; l'emulatore li rifiuta e li conta. Una risposta mancante o interrotta viene richiesta una seconda volta e segnalata; una risposta tardiva a un altro banco viene scartata.
- `tools/hardware/test_patterns.*` (libreria `esx_test_patterns`, non collegata all'app) e comando `make-tests LIBRERIA CARTELLA`: 30 pattern di prova per il confronto audio (CLICK, TEMPO, SWING62, SWING75, LIVELLI, ACCENTO, PAN, PITCH, AMPEG1, AMPEG2, FILTRO, RISONAN, DRUMTUNE, GATEKB1, GATEKB2, GATEDR, GATEDR2, GATEDR3, nove EGnnn per la curva dell'EG Time e tre EGCHK di verifica) costruiti da Init con i campioni mono Rim-3, SynSin, Saw e Strings cercati per nome, più l'audio atteso dal renderer dell'app (48 kHz, due giri, senza Valve Force). La cartella contiene una copia della libreria con i pattern negli ultimi posti del banco D (D.35–D.64), solo come sorgente per `send-pattern` (non da caricare sulla ESX), i WAV attesi e `prove.txt` con cosa suona e cosa misurare. Il ripristino a Init si fa sempre: la D.64 di fabbrica è riconosciuta come Init ma ha 32 step nella Drum 1 oltre la lunghezza. Nel pattern Init l'Accent è attivo su tutti gli step.
- `tools/hardware/audio_compare.*` (nella libreria `esx_test_patterns`): confronto fra registrazione e audio atteso. Ritardo dalla correlazione degli inviluppi a 1 ms, poi attacco per attacco (primo campione a un quarto del picco locale); livello complessivo; per ogni evento scarto di tempo, picchi sinistro/destro, decadimento a −20 dB, centroide spettrale e frequenza fondamentale. `tools/hardware/audio_input_macos.cpp`: registrazione AudioQueue con l'orario del primo campione. Ritardo cercato sulle salite degli inviluppi; per ogni evento anche la velocità di decadimento in dB/s (retta sul livello a 5 ms in dB, fino a 10 dB sopra il rumore); così le note tenute più a lungo non spostano l'allineamento. Comandi `audio-inputs`, `play-tests` (pattern in modifica, attesa che l'ingresso torni al livello a riposo, clock MIDI con orari CoreMIDI, registrazione, confronto, ripristino del pattern in modifica di prima) e `reanalyze`. Risultati del primo giro nell'ultima sezione di ROADMAP.
- `selftest` collega client ed emulatore in memoria, con messaggi spezzati a caso e byte di clock/active sensing inseriti: è il test CTest `esx_hw_selftest`. `selftest --midi` usa porte virtuali CoreMIDI con l'emulatore in un altro processo: su questo Mac quelle porte a volte perdono messaggi esclusivi lunghi e dopo una perdita la connessione resta muta: con build ottimizzate 18 prove su 20 in una serie e 20 su 20 in un'altra; con l'emulatore compilato con AddressSanitizer, o con pause tra i blocchi inviati, falliscono quasi sempre. Non riguarda la logica del client; per verificare il client con i sanitizer usare `--emulator` con una build ottimizzata.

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
- `tools/hardware/`: strumento di prova `esx-hw` per la ESX-1 via MIDI (solo test, non nell'app).
- `tests/test_pattern_tests.cpp`: test dei pattern di prova su una libreria sintetica (valori attesi calcolati a parte).
- `tests/sysex_tests.cpp`: test dei messaggi esclusivi (con un file .esx come argomento verifica anche i dump di quella libreria).
- `tests/pattern_tests.cpp`: test del motore Pattern.
- `tests/pattern_panel_tests.cpp`: test nativi del pannello.

## Verifiche

Passati **5759 controlli in 16 suite CTest**, inclusi 3989 Pattern/Song/Globali, 287 playback, 122 blocchi di step, 320 slice, 33 nuova libreria, 41 messaggi MIDI esclusivi, 314 pattern di prova e 49 confronto audio (con `-DESX_BUILD_HW_TOOL=ON` si aggiunge `esx_hw_selftest`, 12 controlli); **393 controlli nativi UI** (160 Pattern, 85 blocchi di step, 50 slice, 38 Song, 20 Globali, 40 forma d’onda). Nuovo test nativo del dispositivo audio per avvio/clock/loop/stop/fine/riavvio, sette verificatori binari su fixture, test ASan/UBSan del playback. Vedere l’ultima sezione di ROADMAP per gli esiti e i limiti delle prove.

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

- Completare il DSP dei pattern e implementare il playback Song, usando lo stesso renderer.
- Simulazione dello stretch nell’ascolto.

Il backlog descrive possibilità future: non è un ordine di implementarle tutte. Prosegui sull’attività concordata con l’utente, documenta i cambiamenti e distingui sempre verifiche eseguite e verifiche ancora pendenti.

## Blocchi di step integrati in main

Integrato in `main` insieme allo stretch di `06be303`. Sviluppato su `feature/step-blocks`, base `3a55954`, worktree `/Users/giovanni/orca/workspaces/open-electribe/step-blocks`. Nuovo motore `src/step_block.cpp` con snapshot rettangolari di stato/nota/gate, compatibilità delle righe, rispetto di Length/Last step e cronologia atomica. `StepGrid` gestisce selezione e clipboard interne persistenti; `PatternPanel` applica le modifiche; `Editor` instrada Modifica secondo il focus. Nuovi test `step_block_tests.cpp` e `step_block_panel_tests.cpp`. I comandi e i vincoli sono descritti nell’ultima sezione di README e ROADMAP. Lo sviluppo ha usato una build separata da quella del timestretch. Non include la motion sequence nei blocchi.

## Editor slice integrato in main

Prima versione sviluppata su `feature/slice-editor`, base `10aa420`, worktree `/Users/giovanni/orca/workspaces/open-electribe/slice-editor`, commit `afddd02`; integrata in `main`. `src/sample_slices.cpp` gestisce override di tabella/intestazione, confini, split/merge, creazione manuale, durata e rimappatura dei riferimenti Drum/Keyboard nella stessa cronologia. `src/slice_panel.hpp` integra lista, regioni di `WaveView`, ascolto singolo, dialogo riferimenti e undo/redo limitati all’apertura corrente; dopo la chiusura rimane la cronologia comune. Accesso da Modifica → Modifica slice o tasto destro su un campione mono. Build corrente di main in `/Users/giovanni/StudioProjects/open-electribe/build/`; report e build con sanitizzatori dello sviluppo restano nel worktree delle slice (`build/` e `build-sanitize/`). Dettagli e limiti del formato in README e nell’ultima sezione ROADMAP; i word opachi sono preservati sulle regioni esistenti, clonati nella metà destra nuova e azzerati per tabelle nuove, compatibilità fisica ancora da verificare. Test nuovi: `slice_tests.cpp`, `slice_panel_tests.cpp`, `check_slices.py` (quest’ultimo confronta la copia prodotta dal test nativo sulla fixture factory).

# Novità

## 0.1.0 — 14 dicembre 2026

Prima release di Open Electribe, editor nativo per librerie Korg ESX-1 ed
ESX-1SD. Comprende gli editor di campioni, pattern, song e impostazioni
globali, con l’ascolto dei campioni. La riproduzione dei pattern e delle song
non è inclusa.

### Librerie

- Apertura e trascinamento di file `.esx`, con controlli su firme, dimensioni e indirizzi audio.
- Nuova libreria vuota ESX-1 o ESX-1SD (File › Nuova libreria…).
- Salvataggio su copia con verifica di rilettura e sostituzione atomica; il file aperto non viene mai sovrascritto.
- Annulla/Ripristina comune a campioni, pattern, song e impostazioni globali, conservato anche dopo il salvataggio.
- Su macOS: nome, tag e posizione del file dal titolo della finestra.

### Campioni

- Elenco con ricerca, filtri e conteggi; forma d’onda con zoom fino ai singoli frame.
- Marker Inizio, Fine e Inizio loop; Stretch step e Play level.
- Importazione WAV PCM 16 bit mono/stereo, esportazione WAV, sostituzione, eliminazione, copia, spostamento, scambio e appunti anche fra librerie diverse.
- Ascolto del campione con Inizio/Fine, loop e Play level.
- Editor manuale delle slice: confini, divisione, unione, durata in step e rinumerazione dei riferimenti nei pattern, con ascolto della singola slice.

### Pattern

- 256 pattern con ricerca e filtro per banco; nome, BPM e parametri del pattern.
- Sequencer con step, note, gate, Accent, stato delle parti e motion sequence (aggiunta, modifica, eliminazione).
- Parametri di suono delle parti, effetti FX1–FX3, assegnazione dei campioni con ascolto (▶) del campione assegnato.
- Appunti e gestione di pattern, parti e blocchi di step; copia, spostamento e scambio dei pattern con aggiornamento delle Song.

### Song

- 64 song: nome, BPM, Tempo lock, Mute hold, song successiva.
- Catena delle posizioni con pattern e trasposizione; inserimento, eliminazione e spostamento che conservano gli eventi registrati.

### Impostazioni globali

- Memory protect, arpeggiatore, Audio In, clock e messaggi MIDI, pitch bend, canali, note MIDI delle parti, control change e Pattern Set.

### Non inclusi in questa versione

- Riproduzione dei pattern e delle song (renderer, effetti, filtri, motion, time-stretch, Valve Force), che restano in sviluppo sul branch `main`.
- Parte Audio In, rilevamento automatico dei transienti delle slice.

### Verifiche

- macOS 14+ su Apple Silicon, wxWidgets 3.3.4 statico.
- 12 suite CTest del motore e test nativi dell’interfaccia (Pattern, Song, blocchi di step, slice, Globali, forma d’onda) sulla libreria di fabbrica, in sola lettura.
- Non ancora effettuati: collaudo sulla ESX-1 fisica e collaudo interattivo su Windows e Linux. Conservare sempre una copia delle librerie originali.

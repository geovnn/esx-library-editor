# Open Electribe · 0.1

Prima versione C++ con interfaccia nativa wxWidgets per librerie Korg ESX-1.

## Funzioni disponibili

- Apertura e trascinamento di un file `.esx`, con controlli su firme, dimensioni e indirizzi audio.
- Elenco dei campioni presenti, ricerca per nome o slot e filtri mono/stereo/senza assegnazioni.
- Forma d'onda dell'audio reale, con entrambi i canali per i campioni stereo.
- Ascolto ed esportazione del campione completo in WAV PCM 16 bit, alla frequenza memorizzata nel file.
- Nomi, tempo, lunghezza e assegnazioni dei 256 slot pattern.
- Panoramica di nomi, tempo, lunghezza e numero di eventi dei 64 slot song.
- Indicatore della memoria audio, che considera il costo doppio dei campioni stereo.

Il numero nella colonna Pattern indica le assegnazioni dei campioni nei 256 slot, inclusi quelli Init. Non indica quanti pattern li fanno effettivamente suonare: i passi, i mute e gli effetti non vengono ancora simulati.

## Limiti di questa versione

La libreria ESX viene aperta esclusivamente in lettura. Non sono ancora implementati modifica, importazione WAV, salvataggio ESX o annulla/ripristina. I WAV esportati contengono l'audio completo, senza gli effetti del pattern, il ritaglio start/end, il play level o i metadati di loop/slice. L'ascolto segue lo stesso criterio.

I valori Stretch step non ancora interpretati sono indicati come «Da verificare»; il loro valore originale rimane nel documento caricato. Su macOS l'ascolto usa AVAudioPlayer per supportare anche campioni lunghi e arresto immediato.

La build consegnata è per macOS 14 o successivi su Apple Silicon, collegata staticamente a wxWidgets: non richiede Python né un'installazione di wxWidgets. Windows e Linux sono destinazioni del codice condiviso; le relative build e il collaudo sono ancora da effettuare.

## Compilazione

Richiede CMake 3.24+, un compilatore C++17 e wxWidgets 3.2 o successivo con core e base. Su Linux servono anche le dipendenze di sviluppo GTK e un backend audio compatibile con la build wxWidgets.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Per indicare un albero sorgente wxWidgets già scaricato, usare `-DESX_WX_SOURCE=/percorso/wxWidgets`. Per usare uno specifico wx-config, passare `-DwxWidgets_CONFIG_EXECUTABLE=/percorso/wx-config`. Per compilare solo il motore e gli strumenti, usare `-DESX_BUILD_GUI=OFF`.

Il prototipo è stato compilato con wxWidgets 3.3.4, la stessa famiglia di controlli della preview. La dipendenza è fissata per questa build; la scelta della versione per le distribuzioni pubbliche sarà verificata prima del rilascio.

## Struttura

- `src/esx.*`: motore di lettura indipendente dall'interfaccia, dati originali conservati senza modifiche, accesso PCM e conversione WAV.
- `src/app.cpp`: interfaccia wxWidgets e riproduzione tramite il sistema.
- `src/inspect.cpp`: strumento da terminale per ispezione ed esportazione WAV.
- `tests/core_tests.cpp`: fixture sintetica mono/stereo, riferimenti, conversione PCM e casi di input non valido.
- `tests/check_real_file.py`: controllo indipendente di metadati ed esportazioni WAV su un file reale fornito localmente.

```sh
build/esx-inspect file.esx
build/esx-inspect file.esx --wav 000 campione.wav
python3 tests/check_real_file.py --inspect build/esx-inspect --fixture file.esx
```

L'app accetta un percorso ESX come argomento iniziale. Il parser apre i file senza richiedere estensioni diverse o accessi in scrittura.

## Validazione iniziale

Verificati 200 campioni mono in ESX-Factory-Data.esx, con otto frequenze diverse. Il test indipendente confronta tutti i nomi, le frequenze e il numero di frame; confronta inoltre ogni valore PCM esportato su un campione per frequenza e sul campione più lungo. Lo stereo è verificato tramite una fixture sintetica con valori diversi a sinistra e a destra; manca ancora il collaudo con una libreria hardware stereo.

Il file fornito dall'utente non è incluso nei sorgenti o nell'app distribuita. Le copie di collaudo restano nella directory di lavoro locale.

## Riferimenti

Il formato è stato studiato attraverso il codice del progetto originale [Open Electribe Editor v1.2.0](https://github.com/skratchdot/open-electribe-editor/tree/v1.2.0), di skratchdot, che riporta intestazioni EPL 1.0. Questa implementazione usa un nuovo motore C++ e una nuova UI. wxWidgets è distribuito con la wxWindows Library Licence; i relativi avvisi sono allegati alla build.

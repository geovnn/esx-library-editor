# Emulatore come strumento di ricerca

Decisione dell’utente del 14 dicembre 2026: Open Electribe resta un editor di
libreria ESX-1 con editor Pattern e motore audio interno C++. NewTribe-SX viene
usato esclusivamente per documentare informazioni ancora sconosciute.

## Confine del progetto

- Mantenere il renderer interno per ascolto di campioni, Pattern e Song.
- Non integrare l’emulatore nell’app: nessun backend opzionale, selettore del
  motore, collegamento fra processi o dipendenza runtime da Rust/firmware.
- Conservare benchmark e spike come esperimenti separati e riferimenti storici.
  Non portare in main il backend di `spike/emulator-backend` (`fe27fa3`).
- Usare la GUI originale, le prove headless e lo studio del firmware per
  raccogliere osservazioni e chiarire il formato o il comportamento della ESX.
- Le eventuali correzioni dell’editor e del renderer derivano da specifiche
  documentate e test nostri; non importare codice dell’emulatore nel prodotto.

## Metodo per ogni informazione sconosciuta

1. Formulare una domanda precisa e individuare i byte o parametri interessati.
2. Controllare manuale Korg e MIDI Implementation, annotando eventuali contrasti.
3. Fissare commit upstream, firmware stock e hash della libreria di prova.
   Usare copie con una sola variabile modificata e conservare gli originali.
4. Registrare valori iniziali/finali, procedura, dati binari, tracce o audio e
   risultato riproducibile. Distinguere il DSP dal frontend audio dell’emulatore,
   che applica proprie elaborazioni, inclusi filtro DC e simulazione delle valvole.
5. Documentare separatamente: fonte ufficiale, lettura del firmware, osservazione
   nell’emulatore, ipotesi e conferma sullo strumento fisico. Un comportamento
   osservato nell’emulatore non costituisce da solo una conferma hardware.
6. Conservare controesempi e dubbi aperti. Modificare il software soltanto quando
   le evidenze sostengono una regola precisa; aggiungere una verifica indipendente
   della regola e continuare a preservare i byte sconosciuti.

Il collaudo hardware rimane rinviato secondo le istruzioni già presenti nella
roadmap. Questa decisione non autorizza flash o modifiche dello strumento.

## Domande da investigare, senza conclusioni nuove

- Significato dei campi a +4 e +12 nelle regioni slice; assegnazione delle slice
  agli step e comportamento con Beat diverso da 16.
- Curve di EG Time, cutoff, risonanza, modulazione e glide.
- Mappatura degli Edit degli effetti, in particolare divisioni BPM Sync Delay.
- Guadagno di Play level, mixer, pan e accent: spiegare le differenze di livello
  osservate mantenendo separata l’elaborazione del frontend emulato.
- Codifica del tempo frazionario negli eventi Song e gate estesi delle note.
- Interpretazione dei valori grezzi Stretch step 128–254 e casi limite.

Questi punti sono un elenco di ricerca, non verifiche già eseguite. Vanno
prioritizzati in base alle necessità dell’editor di libreria e Pattern.

## Scheda di una scoperta

Per ogni nuova nota tecnica riportare:

- Domanda e stato: ipotesi / osservato in emulazione / documentato da Korg /
  verificato su hardware, con la relativa evidenza.
- Fonte precisa: documento e pagina, oppure commit e percorso del sorgente.
- Firmware, input con hash e procedura riproducibile.
- Risultato, controesempi, limiti e parti ancora sconosciute.
- Conseguenza per formato ESX, editor o renderer interno; eventuale test derivato.

## Esperimenti già conservati

NewTribe-SX esaminato: `7034dd34115604fee83b7f529910aac5fffccfb6`.
Benchmark: branch `research/emulator-benchmark`, commit `7e3a16f`.
Spike di integrazione: branch `spike/emulator-backend`, commit `fe27fa3`, superato
per decisione dell’utente e da non integrare.

Le differenze audio misurate fra i motori restano osservazioni comparative:
non stabiliscono quale sia più fedele alla ESX-1 fisica. Nessuna nuova proprietà
del formato o del DSP viene dichiarata confermata da questa sola decisione.

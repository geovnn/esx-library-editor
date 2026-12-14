# esx-hw — prove con la ESX-1 via MIDI

Strumento per i test, **non fa parte dell'app**. Solo macOS. Legge la memoria della ESX-1 via MIDI e può sostituire solo il pattern in modifica: non invia mai richieste di scrittura né dump di banchi, song o impostazioni globali.

## Compilazione

```sh
cmake -S . -B build-hw -DESX_BUILD_HW_TOOL=ON -DESX_BUILD_GUI=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build-hw --target esx-hw
```

## Uso con la ESX-1

1. Salva su SmartMedia il contenuto della ESX-1 e copia il file `.esx` sul Mac.
2. Collega il MIDI nei due sensi. Sulla ESX-1 attiva il filtro MIDI Exclusive, oppure resta nella pagina dei dump MIDI.
3. `esx-hw ports` elenca le porte; `esx-hw inquiry --port NOME` chiede alla ESX chi è e su che canale risponde.
4. `esx-hw backup CARTELLA --port NOME` scarica impostazioni globali, song e i quattro banchi in una cartella nuova. A velocità MIDI servono circa sette minuti.
5. `esx-hw compare LIBRERIA.esx CARTELLA` confronta la copia con il file salvato su scheda.
6. `esx-hw current-pattern FILE --port NOME --library LIBRERIA.esx` salva il pattern in modifica e dice a quale pattern della libreria è identico (sola lettura).
7. Solo dopo, se concordato: `esx-hw send-pattern LIBRERIA.esx A.01 --backup CARTELLA --port NOME` sostituisce il pattern in modifica e lo rilegge.
8. Confronto audio: `esx-hw play-tests CARTELLA-PROVE CODICE[,CODICE...]|tutti --backup CARTELLA --port NOME --audio NOME --out CARTELLA`. Richiede MIDI Clock su Esterno o Auto (lo legge dalle impostazioni globali), L/R della ESX negli ingressi della scheda e il permesso del microfono per il terminale. Per ogni prova invia il pattern in modifica, lo avvia con il clock MIDI, registra e confronta; alla fine rimanda il pattern in modifica di prima. Scrive `NN-CODICE-registrato.wav`, `NN-CODICE-inizio.txt` (posizione dello Start nella registrazione) e `confronto.txt`. `esx-hw audio-inputs` elenca gli ingressi audio.

## Senza strumento

- `esx-hw reanalyze CARTELLA-PROVE CARTELLA-REGISTRAZIONI` ripete il confronto sulle registrazioni già fatte.
- `esx-hw filter-response CARTELLA-PROVE CARTELLA-REGISTRAZIONI` misura la risposta del filtro nelle prove FLT, RES e FTYPE: per ciascuna nota il livello di ogni armonica della Saw (C2, 65,4 Hz) rispetto alla prima nota di FLTREF (LPF 127), nell'audio dell'app e nella registrazione; stampa taglio a −3 dB, picco e pendenza e scrive tutte le armoniche in `risposta-filtro.csv` nella cartella delle registrazioni.
- `esx-hw make-tests LIBRERIA.esx CARTELLA` crea i pattern di prova per il confronto audio: una copia della libreria con i pattern negli ultimi posti dei banchi C e D (C.63–D.64 con le attuali 66 prove; solo come sorgente per `send-pattern`, da non caricare sulla ESX), l'audio atteso dall'app per ciascuno e `prove.txt` con cosa misurare.

- `esx-hw selftest` prova client ed emulatore collegati in memoria (test CTest `esx_hw_selftest`).
- `esx-hw selftest --midi` usa porte MIDI virtuali e un emulatore in un altro processo. Su macOS queste porte a volte perdono messaggi lunghi: un fallimento lì non riguarda la ESX.
- `esx-hw emulate LIBRERIA.esx --name NOME` crea una ESX-1 finta sulle porte virtuali `NOME`.

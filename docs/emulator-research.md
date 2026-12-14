# Emulatore come strumento di ricerca

La precedente decisione di usare NewTribe-SX soltanto per ricerca è stata
sostituita dalla nuova richiesta dell’utente del 14 dicembre 2026: provare
l’integrazione nella libreria interattiva. Stato corrente e istruzioni in
[emulator-integration.md](emulator-integration.md).

Questo documento conserva il metodo per lo studio del formato e dei
comportamenti sconosciuti. L’anteprima emulata e la ricerca hanno verifiche
distinte: riprodurre audio nell’emulatore non costituisce conferma fisica.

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

Esistono già misure MIDI/audio sulla ESX-1 dell'utente nel branch `claude`
(commit di riferimento `6deed44`): accordatura, inviluppi, filtri e mixer.
Consultarle prima di proporre nuove ipotesi o ripetere una misura. Il loro
contesto è riportato anche nello [studio delle slice](slice-fields.md).
Le nuove prove fisiche richiedono il coordinamento con l'utente; questa attività
di documentazione non autorizza flash o modifiche dello strumento.

## Domande da investigare, senza conclusioni nuove

- Campi a +4 e +12: [studio emulato completato](slice-fields.md), con un caso
  factory discordante. Restano legge completa della coda DSP e conferma fisica;
  assegnazione delle slice agli step e Beat diverso da 16 sono un tema separato.
- Curve di EG Time, cutoff e risonanza: consultare prima le misure già presenti
  in `claude`; completare i casi non coperti, modulazione e glide.
- Mappatura degli Edit degli effetti, in particolare divisioni BPM Sync Delay.
- Guadagno di Play level e casi non coperti: mantenere separata l'elaborazione
  del frontend emulato e usare le misure hardware già esistenti di mixer, pan e
  accent come riferimento, senza trattarli come comportamenti ancora ignoti.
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
Spike iniziale: branch `spike/emulator-backend`, commit `fe27fa3`; ripreso e
esteso su `feature/interactive-emulator` con sessione persistente e sincronizzazione.

Le differenze audio misurate fra i motori restano osservazioni comparative:
non stabiliscono quale sia più fedele alla ESX-1 fisica. Nessuna nuova proprietà
del formato o del DSP viene dichiarata confermata da questa sola decisione.

# Campi delle regioni slice: risultati della ricerca

14 dicembre 2026. **Stato: lettura del firmware stock SD ed evidenze riproducibili
nell'emulatore; nessuna nuova conferma su ESX fisica per questi campi.**

Il progetto mantiene il motore interno. Lo studio iniziale ha aggiunto documentazione
e strumenti separati. Il successivo ricalcolo nell’editor è descritto nella
[sezione dedicata](#ricalcolo-nelleditor-con-confini-fissi); il renderer rimane invariato.

## Risultato

Ogni regione occupa 16 byte big-endian nella tabella
`0x1B4200 + sampleNumber × 2048 + sliceIndex × 16`:

| Offset | Nome proposto | Interpretazione sostenuta dalle prove |
|---|---|---|
| +0 | `start` / S | Inizio della regione, in frame rispetto al campione. |
| **+4** | **`tailLoopStart` / L** | **Punto di ripetizione della coda, relativo a S**, in frame. Il puntatore usato dal firmware corrisponde a S + L. |
| +8 | `endOffset` / E | Fine relativa a S. Nel percorso Slice il firmware usa E + 1 come dimensione e S + E come puntatore finale. La precedente descrizione «numero di frame» va qualificata. |
| **+12** | **`tailGainQ16` / G** | **Rapporto di ampiezza della coda in formato fisso Q16**, con 65536 = 1. Entra nei controlli della coda ripetuta; non ha lo stesso effetto in tutti i tipi di parte. |

I nomi sono descrittivi, scelti per la documentazione: non sono nomi Korg
pubblicati. Il manuale consultato descrive Time Slice, assegnazioni individuali,
Beat e Last Step, ma non questo record binario di 16 byte.
[Manuale Korg, pp.27–30](https://cdn.korg.com/us/support/download/files/9115fd92cd0b3ba561c37b07703f94a9.pdf#page=27).

## Evidenza sul calcolo dei campi

La routine stock a **0x0C093198** scrive esattamente i tre campi a +4, +8 e +12.
Non abbiamo compilato il C decompilato per ottenere questi valori: abbiamo
eseguito le istruzioni SH del BSS stock nel core dell'emulatore e letto il
risultato dalla RAM.

- Corpus: **53 campioni mono con slice, 638 regioni** della libreria factory.
- Rigenerazione esatta dei tre campi: **637/638 regioni**.
- Intervallo osservato E − L: **580…8192 frame**.
- Intervallo osservato G: **37…65536**, ossia circa 0,000565…1 in Q16.
- Per una regione intermedia l'estensione analizzata è la distanza dall'inizio
  della slice successiva. Per l'ultima il chiamante stock usa
  `sample.frames + 1 − S`. Il +1 è necessario per riprodurre i risultati factory.

La routine sceglie raccordi all'interno del PCM: L non è sempre metà della
regione e non è un numero di slice. Per regioni abbastanza lunghe cerca una
fine nella parte finale del tratto e un punto precedente adatto a ripetere la
coda. La distanza di ricerca del raccordo precedente è limitata a 8192 frame.

G è calcolato, per denominatore non nullo, come:

`floor(65536 × P_finale / max(P_finale, P_tratto))`

`P_finale` è il massimo valore assoluto del PCM nella finestra finale esaminata
(264 frame); `P_tratto` è il massimo valore assoluto fra L ed E, con E escluso
nella scansione della routine. Il rapporto riduce il livello del tratto da
riutilizzare in relazione al livello trovato nella zona finale. Non è un
parametro utente di volume della parte. Il calcolo indipendente di questi picchi
sul PCM riproduce G in **638/638 risultati della routine emulata**, incluso il
record rigenerato del caso factory discordante.

La soglia del percorso breve è **1320 frame**: sotto tale valore la routine
scrive L = E = estensione in ingresso e G = 65536. Abbiamo verificato nove
estensioni, comprese 1319, 1320 e 1321; a 1319 ritorna `[1319,1319,65536]`,
a 1320 ritorna `[308,937,42186]` sul PCM di prova. Il caso L = E è quindi un
percorso stock reale, non un errore da rifiutare automaticamente sulla sola
base di questa ricerca. Il comportamento con PCM completamente silenzioso e
le regole generali degli estremi non sono stati studiati.

Fonte: [routine di generazione e ricerca dei raccordi](https://github.com/vxdy/NewTribe-SX/blob/7034dd34115604fee83b7f529910aac5fffccfb6/firmware/sd/c/src/part_0C0903B4.c#L5593),
con chiamante [0x0C092E5C](https://github.com/vxdy/NewTribe-SX/blob/7034dd34115604fee83b7f529910aac5fffccfb6/firmware/sd/c/src/part_0C0903B4.c#L5224).

### Un'eccezione resta aperta

**PercLP-3, slot 177, sesta e ultima slice**:

| Dato | Valore |
|---|---:|
| S | 27698 |
| Estensione data alla routine | 11503 |
| L / E / G conservati nel factory | 4748 / 9980 / 35641 |
| L / E / G rigenerati | 5380 / 11037 / 29538 |

Non è stata stabilita la causa della differenza. Una modifica successiva del
campione o dei confini e una diversa storia di generazione sono possibili
ipotesi, non risultati. I dati originali restano conservati. La corrispondenza
637/638 non giustifica rigenerare automaticamente tutte le slice esistenti.

## Come il firmware usa i campi

Nel percorso della parte Slice, **0x0C0A0E00** prepara il controllo della voce.
Indicando con A l'indirizzo PCM già spostato di S:

- puntatore iniziale = A;
- puntatore della coda = A + 2L;
- puntatore finale = A + 2E;
- dimensione memorizzata = E + 1.

Il fattore 2 deriva dal PCM mono a 16 bit. Questi valori sono stati letti anche
nella voce emulata a `0x0C104F98`, non soltanto dedotti dal C decompilato.

G viene convertito in Q31 e **quadrato** nel percorso osservato. Per le prove
con 0 ≤ G ≤ 65536, ponendo:

- Q = G × 32768;
- C = floor(Q² / 2³¹);
- D = max(1, E − L);
- R = floor((2³¹ − 1) / D);
- B = R − floor(R × C / 2³¹);

la voce conserva C a +116 e B a +112. Le dieci configurazioni della parte Slice
coincidono con questi calcoli, compresi G = 0, 16384, 32768 e 65536. Con G = 0
si osserva C = 0; con G = 65536 si osservano C = 2147483648 e B = 0.
Questa relazione descrive i controlli CPU inviati verso la riproduzione: non è
ancora una ricostruzione completa della legge temporale applicata dal DSP.

Esempio factory SFX-1, prima slice: S = 0, L = 4038, E = 8210, G = 19688.
La voce conserva dimensione 8211, C = 193808672 e B = 468283. Portando solo G a
32768, C diventa 536870912 e B 386053; i tre puntatori restano invariati.

Fonte: [preparazione del controllo della voce](https://github.com/vxdy/NewTribe-SX/blob/7034dd34115604fee83b7f529910aac5fffccfb6/firmware/sd/c/src/part_0C0A0650.c#L948)
e [moltiplicazione a 0x0C0B8966](https://github.com/vxdy/NewTribe-SX/blob/7034dd34115604fee83b7f529910aac5fffccfb6/firmware/sd/c/src/part_0C0B127C.c#L13818).

## Prove audio: una variabile per volta

**40 acquisizioni** di due secondi, stereo i16 a 44,1 kHz, dall'uscita digitale
DSP; frontend audio, valvole simulate, ricampionamento e dispositivo audio
esclusi. Il DSP gira su un solo thread per rendere il confronto riproducibile.

Campione SFX-1 / slot 102; pattern a 60 BPM con un attacco sul primo step;
parametri della parte fissati, effetti, motion, swing e accent disattivati.
Quattro contesti: Drum con slice 0, parte Slice, Drum con All e Keyboard C4 con
slice 0 e gate di quattro step.

Per contesto: riferimento e duplicato identici, tre modifiche a L, quattro a G
e un controllo positivo a E. Le quattro ripetizioni dei riferimenti producono
**PCM identico byte per byte**. I confronti delle varianti non richiedono
allineamento o compensazione del livello.

| Contesto | Modificare +4 | Modificare +12 | Modificare +8 |
|---|---|---|---|
| Drum, slice singola | Cambia il PCM della coda | Cambia il PCM della coda | Cambia il punto da cui il segnale diverge |
| Parte Slice | Cambia il PCM della coda | Cambia il PCM della coda | Cambia il punto da cui il segnale diverge |
| Drum, All | PCM identico | PCM identico | PCM identico |
| Keyboard, slice singola | Cambia il PCM | **PCM identico nei quattro valori provati** | Cambia il PCM |

Per Drum e parte Slice, le modifiche a L e G lasciano identico il primo tratto:
le prime differenze raw arrivano circa **233 ms dopo l'avvio della cattura**,
in prossimità dell'arrivo alla fine della prima regione dopo l'attacco. Il
controllo E = 4096 anticipa la divergenza a circa **139 ms**. Questi tempi
includono l'avvio tramite il tasto emulato: non misurano la latenza audio della
ESX fisica.

Il controllo All dimostra che le differenze dipendono dall'uso della regione,
non da una variazione generale del caricamento della libreria. La Keyboard
mostra che **non si può applicare indiscriminatamente G a tutte le parti**:
l'assenza di effetto è verificata solo per il caso provato, non per ogni
combinazione di Keyboard, gate e inviluppo.

Le catture raw hanno offset DC. Le copie per ascolto applicano lo stesso filtro
DC 0,995 a tutti i casi, senza pareggiare i livelli: un pareggiamento potrebbe
nascondere proprio l'effetto studiato. Non è stato svolto ascolto soggettivo.

## Collegamento con le misure sulla ESX reale

Sono state consultate le note del worktree **`claude`**, a `6deed44`, e i commit
`6f82734`, `9ba1c03`, `50cfe90`, `6046951` e `6deed44`. `ROADMAP.md` e
`tools/hardware/README.md` documentano prove sulla ESX-1 dell'utente, firmware
1.3, MIDI e audio tramite UMC204HD: accordatura, Gate/EG, filtri, Level, Accent
e Pan. Le note indicano volume generale al 33%, Valve Force a 0 e uno squilibrio
L/R della catena di registrazione da considerare nelle misure di panorama.

Queste sono evidenze hardware già disponibili e vanno consultate prima di
considerare sconosciuti quei comportamenti. Le prove elencate non misurano
direttamente L e G delle slice; l'estensione del modello EG delle Drum a Stretch
e Slice è dichiarata non verificata nelle stesse note. Pertanto **questo studio
non attribuisce una conferma fisica ai due campi**, e non usa i vecchi confronti
di livello del renderer come prova della loro funzione.

Non sono stati inviati messaggi MIDI, caricati nuovi pattern sullo strumento o
eseguite nuove registrazioni hardware. Il worktree dell'altro agente è rimasto
intatto. Questa nota riferisce la documentazione delle sue misure, senza
pretendere di averne rianalizzato le registrazioni raw.

## Conseguenze dello studio iniziale per l'editor

- Preservare i valori esistenti resta necessario: non sono semplice padding.
- Cambiare un confine, dividere o unire una slice può richiedere un nuovo L e un
  nuovo G. Copiare gli stessi valori nella regione destra o accorciare E senza
  aggiornare L può produrre L oltre la nuova fine oppure una coda non coerente.
- La creazione precedente inizializzava L e G a zero. Questo non riproduce i valori
  generati dalla routine stock e richiede una verifica dedicata prima di
  considerare musicalmente equivalente una slice creata nell'editor.
- L'API attuale interpreta E come numero di frame. Il percorso firmware studiato
  usa anche E + 1: la semantica dei confini va rivista separatamente con test dei
  casi corti e del DSP, evitando una correzione automatica basata sul solo nome.
- Il renderer interno non riproduce ancora questi metadati della coda. Un suo
  eventuale miglioramento dovrà essere un'implementazione C++ indipendente,
  con verifiche proprie e confronto hardware; nessun backend emulatore.

## Ricalcolo nell’editor con confini fissi

Implementato in `Document::recalculateSliceTail`, C++ indipendente in
`src/sample_slices.cpp`. Non aggiunge dipendenze dal firmware o dall’emulatore.
Il calcolo usa il PCM effettivo, anche dopo importazione, copia o spostamento;
Play level, marker esterni alla regione e mixer non entrano nel calcolo.

La modifica manuale conserva esattamente S e la lunghezza N scelta nell’API
esistente. Non esegue la ricerca stock della fine: spostare automaticamente
il confine contraddirebbe la modifica richiesta. Anche l’interpretazione legacy
di +8 come lunghezza resta invariata; il possibile scarto di un frame con
il firmware richiede ancora una verifica separata.

Per N < 1320: L = N, G = 65536. Per N ≥ 1320:

1. Primo candidato C = N − clamp(floor(N/2), 528, 8192).
2. Si esaminano i 264 punti da C a C + 263. Per ogni punto i si minimizza
   `abs(sum(PCM[i−88:i]) − sum(PCM[i+1:i+89]))`, escludendo il centro.
   A parità si sceglie il candidato successivo, come nella ricerca documentata.
   Tutti i frame letti sono interni alla regione selezionata.
3. Il picco di riferimento è il massimo assoluto negli **ultimi 264 frame
   selezionati**. Il picco della coda è quello di PCM[L:N]. Si scrive
   `floor(65536 × picco_finale / max(picco_finale, picco_coda))`.
4. Se entrambi i picchi sono zero, si usa G = 65536. Se soltanto il picco
   finale è zero, G = 0. Il PCM −32768 è trattato correttamente come modulo
   32768; accumulatore e prodotto Q16 usano aritmetica a 64 bit.

**La finestra finale è un adattamento per l’editing a confini fissi.** Non è la
finestra di ricerca della fine automatica stock; non si rivendica identità
con l’intero produttore firmware né la rigenerazione dei record factory.
La scelta su silenzio completo è una regola esplicita dell’editor: il relativo
comportamento originale non è stato misurato.

Split ricalcola entrambe le metà; merge ricalcola la regione risultante,
compreso l’eventuale spazio fra le due slice. La prima creazione ricalcola
anche la nuova regione. Confini invariati e cambi della sola durata in step
non normalizzano i record. Le regioni non interessate conservano tutti i byte;
il record finale liberato da merge resta inutilizzato e intatto.
Confini, coda e rimappatura dei riferimenti entrano nello stesso passo di
Annulla. Aprire, salvare o copiare una libreria non avvia ricalcoli globali.

Verifica: casi sintetici con risultati fissati per soglie, pareggi, bilanciamento,
polarità, silenzio, fondo scala, rapporto Q16, limiti della regione, copie e
spostamenti; test factory e salvataggio/riapertura/cronologia; confronto binario
indipendente Python della copia prodotta dalla UI. Quest’ultimo valuta ogni
finestra direttamente, mentre il codice nativo aggiorna una somma scorrevole.
Il renderer continua a suonare le regioni one-shot: questa modifica riguarda
il contenuto ESX salvato, non aggiunge una simulazione della coda hardware.

## Riproducibilità e limiti

- NewTribe-SX: `7034dd34115604fee83b7f529910aac5fffccfb6`.
- Firmware **stock SD ESX0103N.BSS / ESX0102D.BDS**, hash nel riepilogo numerico.
  Non sono stati verificati firmware SmartMedia o custom.
- Fixture SHA256: `754d7cc0cbe88becdaa8f3d5c353f20b104d0d525167bd43d781a0e8dd20a445`.
- 638 chiamate al produttore, nove casi di soglia, 40 catture audio e **92
  verifiche** di acquisizione, determinismo, controlli negativi e stato della voce,
  oltre a 638 verifiche indipendenti della formula Q16 e nove dei casi di soglia.
- Sonda, generatore e procedura: [experiments/slice-fields](../experiments/slice-fields/README.md).
- Snapshot numerico: [results-2026-12-14.json](../experiments/slice-fields/results-2026-12-14.json).
- WAV, tracce, librerie di prova e report HTML con ascolti restano in `build/`
  del worktree di ricerca; firmware e sorgenti di terzi non vengono committati.

Il risultato è forte per i percorsi stock SD studiati, con l'eccezione factory
esplicitata. Restano aperti la legge completa della coda nel DSP, altre
combinazioni di parti/parametri, PCM silenzioso, il significato generale dei
confini nei casi brevi e la conferma sulla macchina fisica.

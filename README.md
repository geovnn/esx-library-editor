# Open Electribe · 0.7

Editor C++ con interfaccia nativa wxWidgets per librerie Korg ESX-1.

Il progetto resta una libreria interattiva con editor di campioni, Pattern e Song.
È disponibile una prima integrazione opzionale di NewTribe-SX per l’anteprima
Pattern/Song, con sincronizzazione delle modifiche non salvate senza nuovo
boot. Step, note e gate si aggiornano durante il playback; gli altri edit fanno
ripartire il trasporto. Il renderer C++ resta selezionabile. Uso, compilazione
e limiti in [docs/emulator-integration.md](docs/emulator-integration.md).

## Funzioni disponibili

- Apertura e trascinamento di un file `.esx`, con controlli su firme, dimensioni e indirizzi audio.
- Creazione di una nuova libreria vuota per ESX-1 o ESX-1SD (File › Nuova libreria…, Cmd/Ctrl+N).
- Elenco dei campioni presenti, ricerca per nome o slot e filtri mono/stereo/senza assegnazioni. Ogni voce del filtro mostra il numero di risultati fra parentesi, aggiornato anche durante la ricerca; il contatore separato, la guida alla multiselezione e il pulsante «Seleziona visibili» sotto la lista sono stati rimossi.
- Forma d'onda dell'audio reale, con entrambi i canali per i campioni stereo.
- Selettori Inizio/Fine trascinabili sopra la forma d’onda, con ascolto del tratto scelto; esportazione del campione completo in WAV PCM 16 bit, alla frequenza memorizzata nel file.
- Stretch step e Play level modificabili con menu di scelta, salvati nella copia ESX con Annulla/Ripristina.
- Zoom della forma d’onda fino ai singoli frame, scorrimento e regolazione dei marker con le frecce.
- Editor manuale delle slice mono: regioni sulla forma d’onda, ascolto singolo, confini, divisione/unione e rinumerazione dei riferimenti nei pattern, con Annulla/Ripristina.
- Editor dei 256 pattern: ricerca per nome/slot, filtro A–D, titolo e BPM modificabili, parametri del pattern (lunghezza, beat, last step, swing, roll type, catena FX, scala e nota centrale dell’arpeggiatore), dettaglio e assegnazione dei campioni per le parti, ascolto, collegamento alla scheda Campioni, clipboard e gestione di pattern (copia, taglio, incolla, inizializzazione, copia/spostamento/scambio con aggiornamento Song) e parti (copia, taglio, incolla, scambio, inizializzazione).
- Editor delle 64 song: nome, tempo, Tempo lock, Mute hold, song successiva e catena delle posizioni (pattern e trasposizione), con inserimento, eliminazione e spostamento delle posizioni che mantengono gli eventi registrati. Play/Stop/Loop dell’intera catena, eventi registrati e cursore sincronizzato.
- Impostazioni globali dello strumento: Memory protect, arpeggiatore, modalità Audio In, clock e messaggi MIDI, pitch bend, canali, note MIDI delle parti, mappa dei control change e Pattern Set.
- Indicatore della memoria audio, che considera il costo doppio dei campioni stereo.
- Rinomina dei campioni presenti, con nomi da 1 a 8 caratteri ASCII stampabili, senza accenti e non composti solo da spazi.
- Annulla/ripristina delle modifiche; indicazione dello stato non salvato nel titolo.
- Salvataggio ESX su una copia, con verifica di rilettura e sostituzione atomica della destinazione. Il file caricato, comprese le sue copie collegate tramite hard link o symlink, è protetto dalla sovrascrittura.
- Scelta fra salvare, scartare o annullare prima di chiudere o aprire un'altra libreria con modifiche pendenti.
- Importazione WAV PCM a 16 bit, mono o stereo, da 8000 a 96000 Hz, in uno slot libero del banco corrispondente. Si conservano frequenza e valori PCM originali, senza ricampionamento.
- Scelta del nome e dello slot prima dell'importazione, con memoria richiesta/disponibile e numero di assegnazioni del target. Per impostazione iniziale viene preferito uno slot libero senza assegnazioni.
- Annulla/ripristina anche per importazioni, sostituzioni, eliminazioni, copie e spostamenti, insieme alle rinomine; aggiornamento della memoria e dell’indicatore di modifiche pendenti.
- Sostituzione dell’audio nello stesso slot: mono con mono, stereo con stereo. Nome, livello e assegnazioni dei pattern sono conservati.
- Confronto delle due forme d’onda e ascolto del campione attuale e del nuovo WAV prima di applicare la sostituzione; elenco dei pattern coinvolti e memoria prima/dopo.

- Eliminazione singola e multipla con anteprima degli slot, dell’audio liberato, dello spazio nel file e dei pattern coinvolti. Conferma esplicita per i campioni assegnati; un solo Annulla recupera l’intera selezione.

- Copia e spostamento di uno o più campioni in slot liberi dello stesso banco, con audio, nome, loop, stretch, slice, livello e dati riservati conservati. Con più campioni si sceglie il primo slot libero e gli altri occupano i successivi slot liberi, nell’ordine degli slot di origine; la selezione deve essere tutta mono o tutta stereo. Lo spostamento aggiorna tutte le assegnazioni dei pattern; una destinazione vuota già assegnata richiede conferma esplicita. Un solo Annulla recupera l’intera operazione.
- Scambio di due campioni occupati dello stesso banco («Scambia campione con…»): audio, nome e parametri si scambiano di slot e le assegnazioni dei pattern seguono i suoni, quindi ogni pattern continua a suonare come prima.
- Appunti dei campioni: Copia e Taglia conservano audio e intestazione completi; Incolla li inserisce nei primi slot liberi e senza assegnazioni del banco, a partire dal campione selezionato. Gli appunti restano disponibili aprendo un’altra libreria, così i campioni si possono trasferire fra file ESX. Taglia chiede la conferma dell’eliminazione come il comando Elimina.

Per aprire e salvare una libreria usare il menu File oppure Cmd/Ctrl+O e Cmd/Ctrl+S. I pulsanti Apri e Salva copia sono stati rimossi dalla barra superiore; resta disponibile anche il trascinamento del file ESX.

«Importa WAV…», «Esporta WAV…» ed «Elimina campioni…» sono nel menu Modifica; i tre pulsanti nella pagina Campioni sono stati rimossi. Importazione: Cmd/Ctrl+I. Esportazione del campione selezionato: Cmd/Ctrl+Shift+E. Esportazione ed eliminazione si abilitano quando la selezione è compatibile con l’operazione.

La pagina Campioni inizia direttamente con ricerca e filtro, senza ripetere l’etichetta della scheda sopra i controlli.
Un clic sulla forma d’onda del campione selezionato avvia l’ascolto dal marker Inizio fino al marker Fine incluso; se il loop mono è attivo, raggiunta Fine riparte da Inizio loop e ripete quel tratto fino allo stop. Con loop Off o campioni stereo l’ascolto termina a Fine. Un secondo clic ferma la riproduzione e azzera il contatore; il successivo riparte dal marker Inizio. Durante la ripetizione il cursore torna sul marker del loop e il contatore indica Loop. Il pulsante Ascolta/Ferma è stato rimosso.

Trascinare le etichette Inizio e Fine sopra l’onda per spostare i marker: i numeri indicano le posizioni in frame audio. Le due righe restano distinte anche quando i marker sono vicini; il tratteggio evidenzia l’audio escluso. I marker non possono incrociarsi né superare i limiti dell’audio. Durante il trascinamento l’ascolto si interrompe; al rilascio si registra una sola modifica, annullabile con Cmd/Ctrl+Z. Esc durante il trascinamento lo annulla. Il contatore sotto l’onda mostra la durata del tratto scelto, mentre la lista e l’indicatore della memoria continuano a considerare l’audio completo.

Inizio loop è un terzo marker viola, su una riga dedicata sopra l’onda, al posto del campo nelle proprietà. Nei campioni mono si trascina fra Inizio e Fine; sulla posizione Fine mostra Off e disattiva il loop, trascinandolo a sinistra lo si attiva. Per i campioni stereo mostra un trattino grigio e non è modificabile: il formato ESX non prevede il campo loop stereo. Anche il trascinamento del loop è una singola azione annullabile, salvata con Salva copia ESX. Spostare i marker o cambiare campione interrompe l’ascolto.

La forma d’onda dell’ispettore offre zoom e scorrimento: Cmd/Ctrl+rotella ingrandisce intorno al puntatore; la rotella senza modificatori, la barra orizzontale o un trascinamento sul corpo dell’onda scorrono la vista. Un trascinamento non avvia né ferma l’ascolto; un clic continua a farlo. I pulsanti −/+ e i tasti −/+ aumentano o riducono lo zoom intorno al marker selezionato, se visibile, oppure al centro della vista. «Tutto», Home o 0 ripristinano l’intero campione. Pagina su/giù scorrono la vista; Esc annulla un trascinamento. Ingrandendo abbastanza, sono visibili i singoli valori PCM con punti e linee, senza riutilizzare i picchi della vista generale.

Con il focus sull’onda, cliccare l’etichetta di un marker o usare su/giù per selezionarlo: il bordo bianco indica quello attivo. Sinistra/destra lo spostano di un frame; Maiusc+sinistra/destra di dieci, sempre entro i limiti e senza incrociare gli altri marker. Il loop stereo viene saltato. Le etichette dei marker fuori vista restano ai bordi con una freccia: cliccarle porta la vista sul marker senza modificarlo. I tempi ai bordi indicano il tratto visibile; sotto l’onda sono riportate lunghezza in frame e durata della selezione Inizio/Fine. Spazio avvia o ferma l’ascolto quando il focus è sull’onda.

Lo zoom non modifica PCM, marker, memoria, cronologia o tratto ascoltato: anche fuori vista l’ascolto continua a rispettare Inizio/Fine, loop e Play level. Lo zoom si conserva dopo una modifica dei marker e Annulla/Ripristina sullo stesso campione; cambiare campione ripristina la vista completa. Le anteprime nel dialogo di sostituzione restano viste complete senza controlli di navigazione.

I marker sono salvati con Salva copia ESX e non tagliano il PCM. Un loop mono attivo fuori dal nuovo intervallo viene portato al limite più vicino; un loop disattivato resta disattivato. Gli altri dati loop/stretch/slice restano conservati. La sostituzione con audio diverso reimposta i marker; copia e spostamento conservano il tratto selezionato. L’ascolto nell’ispettore applica Inizio/Fine, loop e Play level, senza simulare effetti del pattern, stretch o slice. Le anteprime nel dialogo di sostituzione confrontano i WAV completi senza loop, applicando a entrambi il Play level del campione attuale.

Nelle proprietà, Stretch step offre Off oppure 1–128 sedicesimi; Play level offre 0 dB e +12 dB, come nel [manuale Korg ESX-1](https://cdn.korg.com/us/support/download/files/9115fd92cd0b3ba561c37b07703f94a9.pdf). Ogni scelta è una modifica annullabile e viene conservata con Salva copia ESX, senza cambiare PCM o memoria occupata. Copia e spostamento conservano i parametri; la sostituzione con un WAV diverso reimposta Stretch step su Off e conserva Play level. Per Stretch step, i valori grezzi da 128 a 254 sono negativi come byte con segno, come Off (255), e sono mostrati come «Off (valore originale N)»: la libreria factory usa 128 su alcuni loop di frase (OrgGliss, FR0, FR1, FR8, FR10) e le parti Stretch non li accettano, come per Off. Il byte resta invariato finché non si sceglie un nuovo valore. Questa lettura non è ancora verificata sullo strumento. Gli altri valori Play level non riconosciuti sono mostrati come «Valore esistente (N)» e mantenuti allo stesso modo. I controlli si disabilitano senza una selezione singola. L’ascolto del campione applica Play level ma non lo stretch; il playback del pattern stira i campioni sulle parti Stretch.

L’ascolto riserva 12 dB di margine a 0 dB, seguendo il comportamento descritto nel [manuale Korg, pagina 20](https://cdn.korg.com/us/support/download/files/9115fd92cd0b3ba561c37b07703f94a9.pdf#page=20): a 0 dB il PCM dell’anteprima viene attenuato di 12 dB, a +12 dB mantiene il livello originale del WAV. Il passaggio aggiunge quindi 12 dB relativi senza introdurre clipping. A 0 dB l’ascolto risulta più basso rispetto alle build precedenti. L’elaborazione riguarda soltanto l’audio temporaneo di ascolto: PCM ESX, esportazione WAV, marker, durata e memoria restano invariati. I valori Play level sconosciuti usano il margine di 0 dB nell’anteprima e restano intatti nel file. Cambiare Play level interrompe l’ascolto; il clic successivo sulla forma d’onda applica il nuovo livello, anche al loop.

Il tasto destro nell’elenco apre il menu contestuale con Esporta WAV, Sostituisci WAV, Elimina campioni, Rinomina campione, Copia campione, Sposta campione, Scambia campione con, Modifica slice, Taglia, Copia, Incolla e Seleziona tutto. Un clic destro su una riga già selezionata conserva la selezione multipla; su un’altra riga seleziona quel campione. Esportazione, sostituzione, rinomina e scambio richiedono un solo campione; eliminazione, copia, spostamento e appunti operano anche su più campioni. Seleziona tutto include soltanto i risultati del filtro corrente. Con il focus sull’elenco, Cmd/Ctrl+X, C e V usano gli appunti dei campioni. Sostituisci WAV resta anche nel menu File; le altre azioni restano nel menu Modifica.

Per le slice, selezionare un campione mono e scegliere **Modifica → Modifica slice…**, disponibile anche con il tasto destro sul campione. La finestra mostra tutte le regioni numerate e la lista con inizio, fine inclusa, durata e step stimato della parte Slice. Un clic sull’onda seleziona la regione e posiziona il taglio; zoom e scorrimento funzionano come nell’ispettore. Trascinare Inizio/Fine oppure modificare i campi numerici e scegliere Applica confini. Le frecce spostano il marker di un frame, Maiusc di dieci. Le regioni devono rimanere ordinate, dentro l’audio e senza sovrapposizioni; gli intervalli vuoti esistenti sono ammessi.

**Ascolta**, Spazio con il focus sull’onda o doppio clic nella lista riproducono soltanto la slice selezionata, una volta, con il Play level del campione; **Ferma** interrompe l’ascolto. **Dividi** separa la regione al frame indicato, senza duplicare o perdere frame. **Unisci successiva** include anche l’eventuale intervallo vuoto fra le due regioni. Il limite è 128 slice. Prima di cambiare la numerazione, una lista mostra le parti Drum/Keyboard interessate e i numeri prima/dopo; conferma applica tabella e riferimenti nello stesso passo di Annulla. All e i riferimenti già inesistenti restano identici. Le parti che puntano alla slice divisa seguono la metà sinistra; quelle che puntano alla slice assorbita seguono la regione unita. La parte Slice mantiene gli step e usa la nuova posizione delle regioni nell’anteprima.

**Crea prima slice** inizializza una regione fra i marker del campione mono, anche importato; poi si divide manualmente. **Durata in step** regola la durata usata per la mappatura della parte Slice (1–128). Il rilevamento automatico dei transienti è ancora da implementare. Le modifiche sono immediate; Chiudi conserva il lavoro in memoria e **Salva copia ESX** lo scrive dalla finestra principale. Annulla/Ripristina nella finestra delle slice opera sulle modifiche della sua apertura corrente; dopo la chiusura tutto resta nella cronologia comune. L’editor scorre verticalmente nelle finestre piccole.

Il PCM, la memoria audio e gli altri parametri non cambiano. Divisione, unione, modifica dei confini e creazione ricalcolano il punto di coda e il coefficiente Q16 delle sole regioni coinvolte. I confini scelti restano esatti; regioni non coinvolte e byte inutilizzati sono conservati. Una conferma degli stessi confini non modifica i metadati originali. Il ricalcolo usa il PCM e una ricerca derivata dallo [studio dei metadati della coda](docs/slice-fields.md#ricalcolo-nelleditor-con-confini-fissi); sotto 1320 frame imposta punto di coda alla fine e coefficiente unitario. Non equivale alla generazione automatica completa del firmware, che può spostare la fine. La compatibilità musicale sulla ESX-1 resta da verificare sullo strumento. L’anteprima interna non riproduce ancora questi metadati; la mappatura software della parte Slice rimane stimata come descritto nella sezione playback.

I pulsanti Rinomina campione, Copia campione, Sposta campione e Sostituisci WAV sono stati rimossi dall’ispettore; le azioni restano nei menu. La rinomina è disponibile anche direttamente nel titolo e tramite F2.

La barra inferiore mostra l’indicatore della memoria a sinistra e la versione a destra. I conteggi dei campioni sono nelle voci del filtro accanto alla ricerca. La memoria comprende barra e durata usata/disponibile in secondi mono equivalenti; se lo spazio non basta, etichetta e testo si abbreviano. Il nome della libreria e l’indicatore delle modifiche pendenti restano nel titolo della finestra. Passando il puntatore sulla barra si leggono i testi completi e l’ultimo messaggio dell’operazione.

Nell’ispettore Pattern, sotto il BPM, ogni parametro del pattern ha un menu di scelta con i valori del [manuale Korg ESX-1](https://cdn.korg.com/us/support/download/files/35a1395f04992adb70f7e12361a3a0e7.pdf): Lunghezza 1–8 battute, Beat 16/32/8Tri/16Tri, Last step 1–16, Swing 50–75%, Roll type 2/3/4, Catena FX (nessuna, 1→2, 2→3, 1→2→3), 31 scale dell’arpeggiatore e nota centrale (C4 = 60). Ogni scelta modifica soltanto i bit del proprio campo, è annullabile e viene salvata con Salva copia ESX. Riducendo Lunghezza o Last step, i dati degli step successivi restano nel file, mascherati come sulla ESX-1, e tornano attivi ripristinando il valore. Come sullo strumento, passare il Beat fra valori pari e terzine riporta Last step a 16 o 12, nello stesso passo di Annulla. I valori grezzi fuori intervallo sono mostrati come «Valore esistente (N)» e restano invariati.

Sotto l’elenco dei pattern, la sezione «Sequencer» riunisce tutto ciò che riguarda le parti, una riga per parte: Drum 1–7B, Keyboard 1–2, Stretch 1–2, Slice, Audio In e Accent. Ogni riga ha, da sinistra:

- nome della parte, con ⚠ quando l’assegnazione richiede attenzione;
- menu del campione, ▶ per ascoltarlo e ↗ per aprirlo nella scheda Campioni (non per Audio In e Accent);
- le quattro caselle di stato salvate nel pattern: M (mute al caricamento), Sw (la parte segue lo swing), Acc (la parte risponde all’Accent) e Out (L/R oppure uscite individuali 3/4); la riga Accent non ne ha;
- i 16 step della battuta scelta nella fila «Battuta» 1–8.

Ogni casella di stato cambia un solo bit dei byte 16–23 dell’intestazione, con l’ordine della tabella TABLE22 della [MIDI Implementation ufficiale Korg](https://github.com/juvation/esx/blob/master/doc/ESX1midiimp.txt). Se il pattern è salvato in modalità Solo (bit 15 della maschera mute), la colonna diventa «Solo», mostra le parti in solo e non è modificabile; una nota sopra il sequencer elenca le parti in solo.

Per gli step: un clic attiva o disattiva uno step; trascinando lungo una riga si ripete lo stesso valore, e l’intero gesto è un solo passo di Annulla. Da tastiera: frecce per spostarsi, Spazio o Invio per cambiare lo step, Pagina su/giù per cambiare battuta. Il tasto destro su una riga svuota la battuta o tutta la parte, oppure ripete la battuta corrente in tutte le battute del pattern (per Keyboard e Audio In con note e gate). Le battute oltre la Lunghezza e gli step oltre il Last step sono attenuati e non modificabili, come sulla ESX-1, ma restano nel file. Gli step con Accent sono arancioni (colpo forte). Formato secondo la TABLE23 della MIDI Implementation Korg: 128 step in 8 battute da 16, byte 0 bit 0 = step 1.

Le righe Keyboard mostrano il nome della nota in ogni step attivo (se la cella è abbastanza larga); Keyboard e Audio In mostrano sotto ogni step attivo una barra lunga quanto il gate, che prosegue sugli step successivi e anche dalla battuta precedente. Su queste righe il primo clic su uno step attivo lo seleziona e il secondo lo spegne; uno step spento conserva la sua nota, come sulla ESX-1 (byte della nota con il bit alto a 1), e riaccendendolo torna la stessa nota. Accanto al titolo «Sequencer», «Nota» e «Gate» modificano lo step selezionato: scegliere una nota accende lo step; il gate va da 0,25 a 128 step (1,00 = uno step; se arriva alla nota successiva la ESX-1 suona legato), con la scala a passi di 0,25, 0,5 e 1 della tabella *T7-1. Audio In ha solo il gate, le altre righe nessuno dei due. Da tastiera, sullo step selezionato: Alt+↑/↓ un semitono, Alt+Maiusc+↑/↓ un’ottava, Alt+←/→ il gate (con Maiusc a passi più ampi). Il tasto destro su una riga Keyboard traspone di un semitono o di un’ottava la battuta o tutta la parte, comprese le note conservate negli step spenti; la voce è disattivata se una nota uscirebbe da C-1–G9. Ogni modifica è un solo passo di Annulla. Formato secondo la TABLE7 (note ai byte 18–145, gate ai byte 146–273 della parte Keyboard) e la TABLE9 (gate Audio In ai byte 28–155).

Nell’ispettore, sotto i parametri del pattern, la sezione «Effetti» mostra i tre effetti FX1–FX3 del pattern: tipo (Reverb, BPM Sync Delay, Short Delay, Mod Delay, Grain Shifter, Cho/Flg, Phaser, Ring Mod, Talking Mod, Pitch Shifter, Compressor, Distortion, Decimator, EQ, LPF, HPF), i due controlli Edit con il nome che hanno sulla ESX-1 per quel tipo (per esempio Time e Level per Reverb, Low Gain e High Gain per EQ) e l’interruttore della motion sequence. I guadagni dell’EQ e l’Offset del Talking Mod sono mostrati da −63 a +63. Per BPM Sync Delay e Mod Delay il tempo è mostrato come divisione dello step (1/64–1/1): la tabella Korg elenca le 14 divisioni senza le soglie, che sono ricavate dividendo 0–127 in parti uguali come nelle altre tabelle Korg, e non sono verificate sullo strumento. Formato secondo le tabelle TABLE11 (byte 1148–1159 del pattern) e TABLE24 della MIDI Implementation Korg. Le parti scelgono l’effetto con «Mandata FX» ed «Effetto»; «Catena FX» collega gli effetti fra loro.

Sotto gli effetti, la sezione «Parte» mostra i parametri di suono della riga selezionata nel sequencer (anche Audio In e Accent, che si selezionano con un clic sul nome o sugli step), raggruppati come sulla ESX-1:

- Suono: livello, pan, pitch (Drum, Stretch, Slice) o glide (Keyboard), start point, reverse, roll;
- Filtro: tipo (LPF, HPF, BPF, BPF+), cutoff, risonanza, EG int.;
- Inviluppo: Amp EG (Gate o EG) ed EG time;
- Modulazione: forma, destinazione, velocità, profondità, sincro BPM;
- Effetto: mandata ed effetto scelto (FX1–FX3);
- Motion sequence: Off, Smooth o TrigHold (Accent: Off o TrigHold).

Ogni parte mostra solo i parametri che ha: Audio In non ha pitch, start point e reverse e modula solo Cutoff, Amp o Pan; Accent ha solo livello e motion. Pitch, EG int. e profondità sono mostrati da −63 a +63, il pan da L64 a R63 con C al centro. Un trascinamento del cursore è un solo passo di Annulla; menu e caselle scrivono subito. Sono scritti solo i bit del parametro: i bit riservati, che nei dati factory sono spesso diversi da zero, restano invariati. Formato secondo le tabelle TABLE6–TABLE10 della MIDI Implementation Korg.

Per Drum e Keyboard la voce «Slice», in cima alla sezione «Suono», sceglie cosa suona del campione Slice assegnato: «All» suona tutto il campione come un colpo unico, 1–N una sola slice, numerate da 1 come i tasti degli step nel manuale della ESX-1. Il menu elenca soltanto le slice presenti nel campione; senza un campione Slice assegnato la voce mostra il valore memorizzato ma non è modificabile, come sullo strumento. «All» imposta solo il bit alto del byte e conserva gli altri bit. Il numero di slice di un campione è il byte 37 della sua intestazione, che nei 200 campioni factory corrisponde sempre alle slice usate nella tabella delle slice.

Sotto la riga Accent, la corsia «Motion sequence» mostra i valori registrati di un parametro per i 16 step della battuta, allineati agli step. Il menu a sinistra elenca le registrazioni del pattern (fino a 24, per esempio «Drum 2 · Level» o «FX2 · Edit 1»); selezionando una parte si passa alla sua prima registrazione. Trascinando nella corsia si disegnano i valori (Alt+trascina li cancella: lo step resta senza valore e conserva l’ultimo valore nel file, come sulla ESX-1); da tastiera, ↓ dalla riga Accent entra nella corsia, Alt+↑/↓ cambiano il valore (con Maiusc di 8), Canc lo cancella. Il tasto destro cancella i valori della battuta o di tutta la registrazione, oppure ripete la battuta in tutte le battute. Ogni gesto è un solo passo di Annulla. I valori sono nella scala 0–127 dei controlli MIDI e il suggerimento li mostra come la ESX-1 (per esempio LPF/HPF per il tipo di filtro, L/C/R per il pan, i nomi degli Edit dell’effetto scelto). Se la Motion della parte o dell’effetto è disattivata, la corsia lo segnala: la ESX-1 non riproduce la registrazione. Il pulsante «+» accanto al menu aggiunge una registrazione: il menu propone prima i parametri della parte selezionata, poi le altre parti e gli Edit degli effetti con i nomi del tipo scelto; i parametri già registrati sono disattivati. La nuova registrazione parte senza valori, viene inserita in ordine di parametro come fa la ESX-1 e, se la Motion della parte o dell’effetto era disattivata, la attiva nello stesso passo di Annulla (Smooth per le parti, TrigHold per Accent). Il pulsante «−» elimina la registrazione mostrata e compatta le successive; la Motion della parte resta com’era. Le registrazioni sono al massimo 24 per pattern. Formato secondo le tabelle TABLE12 e TABLE25 della MIDI Implementation Korg (byte 1160–4279 del pattern).

Il sequencer usa controlli compatti per mostrare tutte le 16 righe in una finestra normale; il divisore fra elenco dei pattern e sequencer si può trascinare e il sequencer mantiene l’altezza scelta: quando la finestra si allarga di nuovo, lo spazio torna prima al sequencer. Nelle finestre piccole il sequencer scorre in verticale e in orizzontale.

Su macOS il titolo mostra il nome e l’icona nativa del file: la freccia accanto al titolo apre il pannello AppKit con nome, tag Finder e posizione, come in TextEdit. Cmd+clic sul titolo apre il menu del percorso. «File → Rinomina libreria…» e «File → Sposta libreria…» danno accesso alle rispettive operazioni. Il nome deve mantenere l’estensione .esx; una destinazione esistente non viene sostituita da uno spostamento.

Nome e posizione agiscono sul file associato alla finestra; i tag sono metadati Finder del medesimo file. Queste operazioni conservano i dati ESX e la cronologia: le modifiche ai campioni rimangono in memoria fino a «Salva copia». AppKit può salvare i propri metadati riportando nel file gli stessi byte già presenti su disco, senza serializzare le modifiche ai campioni. I metadati pendenti vengono completati prima di chiudere, cambiare libreria o salvare una copia. Dopo «Salva copia» il pannello rappresenta la copia salvata. Su Windows e Linux resta il titolo «Open Electribe — nome.esx» con asterisco per le modifiche pendenti.

Per rinominare: modificare direttamente il titolo del campione, sopra la forma d’onda. Lo slot resta separato e non modificabile; il campo Nome nelle proprietà è stato rimosso. Invio o cambio di focus conferma, Esc scarta il testo non confermato. Il nome accetta da 1 a 8 caratteri ASCII stampabili, non solo spazi; un nome non valido ripristina quello precedente con un messaggio. «Rinomina campione…», doppio clic sulla riga e F2 attivano lo stesso titolo editabile. La rinomina supporta Annulla/Ripristina; i comandi di salvataggio confermano anche il testo ancora in modifica. «Salva copia ESX…» (Cmd/Ctrl+S) apre il dialogo di destinazione; una copia precedente può essere sostituita soltanto dopo la conferma nel dialogo. Il salvataggio conserva la cronologia annulla/ripristina.

Per importare: aprire una libreria ESX, scegliere «Modifica → Importa WAV…» (Cmd/Ctrl+I), scegliere il WAV, il nome e uno slot libero. Lo slot mono usa numeri 000–255; quello stereo 000S–127S. I riferimenti dei pattern non vengono riscritti: se un pattern era già assegnato a uno slot vuoto, userà il campione appena importato in quello slot.

Per sostituire: selezionare un campione e scegliere «Sostituisci WAV…» dal menu con tasto destro o dal menu File (Cmd/Ctrl+Shift+I), quindi scegliere un WAV dello stesso tipo mono/stereo. Il dialogo confronta i due audio e consente di ascoltarli, fermare l’ascolto, annullare o applicare. La memoria disponibile considera lo spazio recuperato dal vecchio audio: non serve uno slot libero. Inizio e fine vengono reimpostati sull’intero WAV, loop/stretch/slice disattivati e i relativi dati slice azzerati. Nome e livello restano invariati. Se frequenza, canali e PCM sono identici non cambia nulla, inclusi i vecchi marker. Una sostituzione si può annullare e ripristinare anche dopo il salvataggio; il file di partenza resta protetto.

Per eliminare: selezionare una o più righe (Cmd/Ctrl+clic o Maiusc+clic) e scegliere «Modifica → Elimina campioni…». Con il focus nell’elenco, «Modifica → Seleziona tutto» (Cmd/Ctrl+A) include soltanto i risultati del filtro attuale. L’anteprima mostra i campioni e i pattern coinvolti; per slot assegnati è necessario spuntare la conferma prima di poter eliminare. I riferimenti dei pattern restano invariati e puntano agli slot vuoti. Gli altri campioni non vengono rinumerati. Salva copia conserva la cronologia, ma chiudere o riaprire la libreria la azzera. Gli slot liberati sono immediatamente disponibili per importare nuovi WAV.

Per copiare o spostare: selezionare un solo campione e scegliere «Copia campione…» (Cmd/Ctrl+Shift+C) o «Sposta campione…» (Cmd/Ctrl+Shift+M) dal menu Modifica o dal menu con tasto destro. La destinazione appartiene allo stesso banco mono/stereo ed è libera. L’anteprima mostra memoria prima/dopo, assegnazioni aggiornate e liste dei pattern. La copia mantiene i riferimenti dell’originale; lo spostamento riscrive tutti i riferimenti all’origine verso il nuovo slot, quindi libera l’origine. Se alcuni pattern puntavano già alla destinazione vuota, è richiesta una conferma perché useranno il nuovo suono. La copia richiede memoria aggiuntiva, incluse intestazioni e padding; lo spostamento conserva la memoria usata. Un solo Annulla recupera campione e assegnazioni.

Il numero nella colonna Pattern indica le assegnazioni dei campioni nei 256 slot, inclusi quelli Init. Non indica quanti pattern li fanno effettivamente suonare: i passi, i mute e gli effetti non vengono ancora simulati.

## Pattern 0.7

L’elenco a sinistra offre ricerca per nome o slot e filtro per banco A–D. Selezionare un pattern per aprire l’ispettore a destra: il titolo è editabile (1–8 caratteri ASCII stampabili) e il tempo accetta 20,0–300,0 BPM con un decimale, usando virgola o punto. Invio o cambio focus confermano, Esc scarta il testo non confermato. La lunghezza resta in lettura. Il documento e il titolo della finestra segnalano le modifiche in memoria; Salva copia ESX le conserva su un nuovo file protetto dalla sovrascrittura dell’originale. Anche Salva, cambio scheda e chiusura confermano prima i campi ancora in modifica.

Il menu del campione di ogni riga del sequencer assegna un campione presente e compatibile oppure Off. Il simbolo ⚠ accanto al nome compare solo quando l’assegnazione richiede attenzione (campione mancante o non compatibile, riferimento non riconosciuto, parte che non suona per la coppia stereo, stereo usato solo come L): il suo suggerimento spiega il motivo, quello del menu riporta il dettaglio completo. Un clic sulla riga, sulle sue caselle di stato o sui suoi step la seleziona come destinazione di appunti, scambio e inizializzazione della parte; le frecce su/giù spostano la selezione e il tasto destro apre il menu della parte. I riferimenti mancanti o sconosciuti già nel file sono mostrati e conservati finché non vengono cambiati. Stretch propone campioni con Stretch step attivo, Slice campioni mono con dati Slice; Audio In e Accent non hanno un’assegnazione campione.

Come documentato nel [manuale Korg, pagina 46](https://cdn.korg.com/us/support/download/files/9115fd92cd0b3ba561c37b07703f94a9.pdf#page=46), uno stereo su Drum 1/3 o Stretch 1 rende silenziosa la parte abbinata 2/4 o Stretch 2: l’ispettore lo segnala e ne conserva l’assegnazione. Le altre parti che ricevono uno stereo usano solo il canale sinistro sullo strumento, indicato nella colonna Stato.

▶ riproduce il campione assegnato con Inizio/Fine, loop e Play level e diventa ■ durante l’ascolto; un secondo clic ferma, mentre ▶ su un’altra riga passa a quel campione. Alla fine di un ascolto singolo il pulsante si ripristina e l’audio temporaneo viene eliminato. Cambiare pattern o scheda, o modificare un’assegnazione, interrompe l’ascolto; avviarlo ferma il playback del pattern. L’anteprima non applica intonazione, inviluppi, filtri, effetti o stretch della parte e non riproduce il pattern completo. ↗ («Mostra in Campioni») apre lo slot nella scheda Campioni, rimuovendo eventuali filtri che lo nasconderebbero.

Nome, BPM e assegnazioni entrano nella stessa cronologia delle operazioni sui campioni. Annulla/Ripristina aggiornano entrambe le schede e i conteggi delle assegnazioni; il salvataggio conserva la cronologia della sessione. Spostare un campione rimappa anche le assegnazioni appena modificate. Le modifiche puntuali ai metadati scrivono soltanto i byte del campo scelto; PCM, step, effetti, motion sequence, Song e dati riservati restano intatti.

Sono inoltre disponibili **clipboard e gestione di pattern e parti** tramite il menu `Pattern`, i comandi contestuali di `Modifica` (`Taglia`/`Copia`/`Incolla` sul widget con il focus, senza interferire con i campi di testo) e i menu contestuali con tasto destro sull’elenco pattern e sulla tabella delle parti:
- **Pattern**: copia/taglia/incolla dell’intero blocco da 4280 byte (parti, sequenze, effetti, motion sequence, titolo, BPM, lunghezza), ripristino Init, e dialoghi per **Copia pattern in…**, **Sposta pattern in…** e **Scambia pattern con…** con anteprima e aggiornamento opzionale dei riferimenti nelle Song attive.
- **Parti**: copia/taglia/incolla tra parti della stessa famiglia (Drum, Keyboard, Stretch, Slice, anche fra pattern diversi), scambio tra parti compatibili nello stesso pattern e inizializzazione della singola parte.

È disponibile una prima anteprima Drum/Keyboard/Stretch/Slice del pattern (vedi «Prima anteprima audio dei pattern»); la parte Audio In resta da implementare. È disponibile anche il playback delle Song descritto sotto.

### Playback delle Song

Nella scheda **Song**, selezionare una song e premere **Play Song**. Parte dalla prima posizione; il pulsante diventa **Stop Song**. La selezione segue la song e la posizione in ascolto e il contatore mostra battuta e step. **Song successiva** viene rispettata automaticamente, anche nei collegamenti ciclici; **Loop** ripete tutta la catena quando l’ultima song ha Song successiva Off. Una catena già ciclica continua anche senza Loop. Lo stop o la fine ripristinano i controlli; il Play successivo riparte dalla prima posizione della song attualmente selezionata.

Il tempo segue **Tempo lock**: attivo usa il BPM della song, disattivo carica quello del pattern quando cambia il pattern; una posizione che ripete lo stesso pattern mantiene il tempo corrente. Gli eventi di tempo registrati aggiornano il tempo anche con Tempo lock attivo. **Mute hold** mantiene mute/solo fra pattern diversi; da disattivato si carica lo stato del nuovo pattern, mentre ripetendo lo stesso pattern lo stato corrente resta. All’inizio di ogni song si parte dai mute del suo primo pattern. La trasposizione della posizione riguarda soltanto le parti Keyboard.

Sono riprodotti gli eventi registrati di note Drum/Keyboard/Stretch/Slice e Accent, tempo, mute/solo e controlli delle parti e degli effetti (incluse Motion e Catena FX), secondo le [tabelle 17–21 e 25 della MIDI Implementation Korg](https://github.com/juvation/esx/blob/master/doc/ESX1midiimp.txt). I controlli continui interpolano linearmente fra valori registrati e mantengono l’ultimo valore, con priorità rispetto alla motion del pattern; le note registrate sostituiscono quelle del pattern sullo stesso step/parte e non riapplicano Swing/Roll alla performance già registrata. Gli eventi su step mascherati da Length/Last step restano nel file ma non suonano. La gestione di tempo, mute e priorità segue il [manuale Korg, pagine 76–81](https://cdn.korg.com/us/support/download/files/35a1395f04992adb70f7e12361a3a0e7.pdf#page=76).

Il playback usa gli stessi campioni, filtri, motion, effetti e timestretch dell’anteprima Pattern; prende il valore Tube scelto nella scheda Pattern. Su macOS il flusso audio continua fra posizioni e song, con timing frazionario senza arrotondare ogni posizione e con le code degli effetti che proseguono quando viene tolta la mandata. I dati sono preparati all’avvio e condividono il PCM; l’ascolto non modifica il documento o la cronologia. Modificare la song, scegliere manualmente un’altra posizione/song, cambiare scheda, ascoltare un campione o un pattern, cambiare libreria e chiudere interrompono la Song. In questa versione le modifiche non vengono applicate durante il playback Song.

Limiti: Audio In non viene riprodotto; la fedeltà sonora resta quella stimata del renderer Pattern. Nei file factory tutti i 216 eventi di tempo usano BPM interi codificati con lo shift di 7 bit, diversamente dal diagramma della tabella MIDI; le frazioni a 7 bit e i gate estesi delle note registrate richiedono confronto hardware. Una catena che richiede oltre 256 MiB di metadati preparati o contiene un’operazione evento non riconosciuta viene rifiutata con un errore. Il fallback wx prerenderizza fino a 10 minuti per catena e può avere un’interruzione al passaggio al loop; compilazione sintattica verificata, esecuzione Windows/Linux non collaudata in questa tappa.

### Song

La scheda Song elenca le 64 song con slot, nome, tempo, numero di posizioni ed eventi registrati. A destra si modificano la song selezionata e le sue posizioni:

- **Nome** (fino a 8 caratteri; vuoto per una song senza nome) e **BPM** (20,0–300,0): Invio o cambio di focus confermano, Esc annulla.
- **Tempo lock** (la song suona al suo tempo invece di quello dei pattern), **Mute hold** (lo stato di mute resta da un pattern al successivo) e **Song successiva** (Off o una delle 64 song).
- **Posizioni**: l’elenco mostra per ogni posizione il pattern, la trasposizione delle parti Keyboard (−24…+24 semitoni) e gli eventi registrati. I menu sotto l’elenco cambiano pattern e trasposizione della posizione selezionata. **Inserisci** aggiunge dopo la posizione selezionata una sua copia senza eventi; **Elimina** (o Canc) la rimuove insieme ai suoi eventi, chiedendo conferma se ne ha; **↑**/**↓** (o Alt+↑/↓) la spostano con i suoi eventi. Una song ha da 1 a 256 posizioni.

Gli eventi registrati sulla ESX-1 (mute, parametri, note, tempo) non sono modificabili, ma seguono le loro posizioni: inserendo, eliminando o spostando una posizione gli eventi successivi vengono rinumerati e quelli delle song seguenti compattati, come li scrive lo strumento. Se l’area degli eventi del file non ha la forma prevista (più di 20000 eventi o eventi su posizioni inesistenti), le posizioni delle song con eventi restano modificabili ma non si possono inserire, eliminare o spostare. Ogni modifica è un passo di Annulla nella cronologia comune. Formato secondo le tabelle TABLE15–TABLE21 della MIDI Implementation Korg (song a 0x130000, eventi a 0x138400).

### Impostazioni globali

La scheda Globali mostra le impostazioni del Global mode salvate nel file (TABLE13, 192 byte a 0x20):

- **Generale**: Memory protect, direzione dell’arpeggiatore (Normal/Reverse), Audio In solo L (mono) o stereo.
- **MIDI**: clock interno, esterno o automatico; pitch bend da −12 a +12; canali di Keyboard 1, Keyboard 2 e delle parti Drum/Stretch/Slice/Audio In (1–16); ricezione e trasmissione di note, System Exclusive, control change e program change.
- **Note MIDI delle parti**: la nota di ciascuna delle 13 parti non Keyboard (TABLE27).
- **Control change**: il numero di CC dei 33 controlli (TABLE28), fra quelli assegnabili 1–5, 7–31, 33–37, 39–95.
- **Pattern set**: i pattern richiamati dai 16 tasti step negli 8 gruppi (128 posizioni). L’ordine gruppo per gruppo è ricavato dal manuale ESX-1 (16 tasti, gruppi scelti con i tasti Select) e non è verificato sullo strumento.

Ogni modifica è un passo di Annulla e scrive un solo byte; i quattro interruttori dei messaggi MIDI scrivono solo il proprio bit e i byte riservati restano invariati. I valori fuori intervallo già presenti nel file sono mostrati come «Valore esistente» e conservati.

Verifiche macOS: 656 controlli in otto suite, inclusi 116 sul motore Pattern (metadati, 2801 scelte BPM, assegnazioni, clipboard/trasferimenti pattern e parti, riferimenti Song); 50 verifiche con eventi wx sintetici sul pannello Pattern e 40 sulla forma d’onda in finestre native separate sulla fixture factory in sola lettura, più verifica binaria indipendente dello spostamento pattern con aggiornamento delle Song su `ESX-Factory-Data.esx` (cambiati soltanto origine, destinazione e le posizioni previste nella Song 1; originale invariato). Il test del pannello verifica le chiamate audio, non la qualità sonora; prove hardware rimandate e VM non ripetute. Il test nativo facoltativo si compila con `-DESX_BUILD_GUI_TESTS=ON` e richiede una sessione desktop e la fixture factory verificata.

## Finestra compatta

All’avvio la finestra viene dimensionata e posizionata nell’area utile del monitor, tenendo conto di barra menu e Dock. Un controllo dopo la visualizzazione mantiene l’intero riquadro sullo schermo, con un margine di sicurezza; i successivi spostamenti manuali restano liberi. Su schermi più piccoli anche il limite minimo si adatta allo spazio disponibile.

La finestra principale può essere ridotta fino a 760 × 520 unità logiche, rispetto al precedente minimo di 1080 × 820. Nelle finestre basse l’intestazione decorativa viene nascosta e i margini ridotti; con più spazio ricompare automaticamente. Ricerca e filtro si dispongono in verticale quando la lista è stretta. I dettagli del campione scorrono separatamente, per raggiungere proprietà, rinomina e sostituzione anche con poca altezza. Il nome del file e i riepiloghi lunghi usano i puntini di sospensione.

Verifica locale macOS completata con la libreria reale: riduzione al minimo, scorrimento dei dettagli fino agli ultimi comandi, ricerca BD-19, apertura e annullamento della rinomina, schede Pattern/Song e ritorno al layout ampio. Nessuna nuova prova nelle VM è stata eseguita per questa modifica.

## Nuova libreria

File › Nuova libreria… (Cmd/Ctrl+N) chiede il modello, ESX-1 (SmartMedia) o ESX-1SD (scheda SD), e poi il nome del nuovo file. Le modifiche non salvate della libreria aperta vanno prima salvate o scartate, come all'apertura di un altro file. La libreria viene scritta, riletta per verifica e aperta. Un file esistente non viene mai sostituito: va scelto un nome nuovo. Come per ogni libreria aperta, le modifiche successive si conservano con Salva copia ESX su un altro file.

Contenuto della libreria vuota:
- nessun campione, con tutti i 256 slot mono e 128 stereo liberi;
- 256 pattern Init a 120 BPM, come li scrive «Inizializza pattern», con tutte le parti su Off;
- 64 song vuote;
- Pattern Set da A.01 a B.64 in ordine;
- impostazioni globali come nelle librerie Korg esaminate: Memory Protect disattivato (le librerie di fabbrica lo hanno attivo), Audio In Stereo, clock interno, tutti i messaggi MIDI abilitati, pitch bend +2, canali 1, 2 e 10;
- note delle Drum e mappa dei controller ai valori predefiniti delle tabelle MIDI Korg.

I due modelli hanno la stessa struttura e differiscono solo per le firme nelle intestazioni (byte 12–19 e 0x1B000C–0x1B0017). Tutte le librerie ESX-1 e ESX-1SD esaminate hanno la firma del proprio modello qualunque sia il contenuto, quindi non sono checksum. La libreria vuota coincide con un file Blank in formato SD nelle intestazioni, nelle impostazioni globali, nelle song, nell'intestazione dei campioni e nella chiusura dell'area audio. Differisce dove quel file conserva dati residui: aree non usate, slot campione vuoti, tabelle delle slice, Pattern Set; in più i suoi pattern hanno nome vuoto, cassa in quattro sulla Drum 1 e campione 000. Il caricamento sulla ESX-1 non è ancora verificato.

## Limiti di questa versione

Il file caricato viene aperto in lettura e mantenuto intatto. Una sola rinomina conserva tutti gli altri byte originali; importazione, sostituzione, eliminazione, copia e spostamento ricostruiscono i blocchi audio nell’ordine degli slot e aggiornano indirizzi, contatori e fine del file. Il PCM e il padding degli altri campioni, le song e le sezioni sconosciute restano invariati. Lo spostamento modifica nei pattern soltanto i riferimenti esatti allo slot di origine; tutte le altre parti e tutti gli altri byte dei pattern restano invariati. Sono ammessi solo file ESX con blocchi audio contigui e intestazioni riconosciute; un layout diverso viene rifiutato prima di modificare il documento.

L'importazione supporta WAV RIFF PCM classico a 16 bit. Float, PCM a 24/32 bit, WAV extensible, audio compresso, più di due canali e frequenze fuori da 8–96 kHz vengono rifiutati con un messaggio. I metadati WAV di loop/slice non sono trasferiti: viene importato il campione audio completo. Il controllo della capacità include anche intestazioni e padding dei blocchi, oltre alla memoria PCM.

I WAV esportati contengono l'audio completo, senza gli effetti del pattern, il ritaglio start/end, il play level o i metadati di loop/slice. L’ascolto del campione rispetta invece Inizio/Fine, loop e Play level.

Su macOS l’ascolto singolo usa AVAudioPlayer; quello in loop usa AVAudioEngine/AVAudioPlayerNode con l’introduzione e il buffer ripetuto accodati prima dell’avvio. Il cursore segue il tempo del player. Windows/Linux riutilizzano wxSound con ripetizione nativa del tratto in loop e timer per il primo passaggio: quel passaggio può avere un’interruzione dipendente dal backend audio. Il fallback ha superato il controllo sintattico con gli header locali; le prove nelle VM non sono state ripetute.

La build 0.7 è compilata e verificata su macOS 14 o successivi, Apple Silicon, con wxWidgets statico: non richiede Python né un’installazione di wxWidgets. Le build e le verifiche Windows/Kali documentate più avanti riguardano la 0.5. Le prove multipiattaforma non sono state ripetute, su richiesta dell’utente. La Preview 0.7 usa `-DESX_BUNDLE_ID=local.openelectribe.editor.preview07` e resta separata dalla 0.6.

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

- `src/sample_transfer.cpp`: copia e spostamento con snapshot dei campioni e rimappatura dei riferimenti nei pattern.
- `src/esx.*`: motore di lettura indipendente dall'interfaccia, dati originali conservati senza modifiche, accesso PCM e conversione WAV.
- `src/file_save.cpp`: scrittura su file temporaneo nella cartella di destinazione, sincronizzazione, rilettura e completamento atomico del salvataggio. Gli errori lasciano il documento modificato e la destinazione precedente intatta.
- `src/wav.*`: lettura WAV con controlli su RIFF, chunk, formato, frequenza, byte rate, allineamento e dimensioni.
- `src/app.cpp`: interfaccia wxWidgets e riproduzione tramite il sistema.
- `src/inspect.cpp`: strumento da terminale per ispezione, esportazione e modifiche su copia, compresa l’eliminazione.
- `tests/core_tests.cpp`: fixture sintetica mono/stereo, riferimenti, conversione PCM e casi di input non valido.
- `tests/slice_tests.cpp`: motore delle slice, byte preservati, riferimenti, cronologia e operazioni miste; accetta anche il percorso della fixture factory per verificare tutti i suoi campioni slice.
- `tests/slice_panel_tests.cpp`: test nativo facoltativo dell’editor slice (fixture factory e percorso di una nuova copia ESX).
- `tests/check_slices.py`: confronto binario indipendente della copia prodotta dal test nativo, con `--fixture`, `--edited` e `--report`.
- `tests/check_real_file.py`: controllo indipendente di metadati ed esportazioni WAV su un file reale fornito localmente.
- `tests/check_edits.py`: confronto byte per byte del salvataggio e della rinomina su un file reale, verifica del PCM e protezione degli originali.
- `tests/import_tests.cpp`: WAV, importazione, sostituzione, eliminazione mono/stereo e multipla, capacità, riferimenti, cronologia mista e layout ESX non supportati.
- `tests/check_imports.py`: importazione su un file reale e verifica indipendente di tutti i campioni preesistenti, canali, padding, sezioni non audio, contatori e marker finali.

```sh
build/esx-inspect file.esx
build/esx-inspect file.esx --wav 000 campione.wav
build/esx-inspect file.esx --save-copy copia.esx
build/esx-inspect file.esx --rename 000 TEST-BD1 test-rinomina.esx
build/esx-inspect file.esx --import input.wav 000S Sample copia-importata.esx
build/esx-inspect file.esx --import input.wav auto Sample copia-importata.esx
python3 tests/check_real_file.py --inspect build/esx-inspect --fixture file.esx
python3 tests/check_edits.py --inspect build/esx-inspect --fixture file.esx
python3 tests/check_imports.py --inspect build/esx-inspect --fixture file.esx
```

L'app accetta un percorso ESX come argomento iniziale. Il parser apre i file senza richiedere estensioni diverse o accessi in scrittura.

## Validazione iniziale

Verificati 200 campioni mono in ESX-Factory-Data.esx, con otto frequenze diverse. Il test indipendente confronta tutti i nomi, le frequenze e il numero di frame; confronta inoltre ogni valore PCM esportato su un campione per frequenza e sul campione più lungo. Lo stereo è verificato tramite una fixture sintetica con valori diversi a sinistra e a destra; manca ancora il collaudo con una libreria hardware stereo.

Per la versione 0.2 i 64 controlli del motore coprono anche cronologia e stato modificato, ramificazioni dopo annulla, nomi non validi, conservazione del padding originale, rinomina mono/stereo, scrittura/rilettura, salvataggi falliti e protezione del file di partenza e dei suoi alias. Sul file reale, il salvataggio senza modifiche coincide con l'originale; rinominando lo slot 000 in TEST-BD1 cambiano esattamente i byte 0x1B0100–0x1B0107, con tutto il PCM e gli altri campioni invariati.

Il collaudo fisico sulla ESX-1 è rimandato dall'utente. È registrato come attività da fare in [ROADMAP.md](ROADMAP.md), con prove specifiche per rinomina, stereo e importazione. Lo sviluppo prosegue senza considerare superata questa verifica.

Per la versione 0.3 sono passati 126 controlli automatici (64 generali e 62 di importazione). La verifica indipendente importa un WAV mono e uno stereo nella libreria reale e confronta tutti i 200 campioni preesistenti, il PCM e il padding, i dati non audio, i contatori e il marker finale. Riaprendo e salvando il risultato si ottiene un file identico.

Collaudato su macOS il flusso dalla UI: apertura della libreria, importazione stereo a 48 kHz, riproduzione, annulla/ripristina, salvataggio su copia, riapertura dal pannello Apri ed esportazione WAV. Il PCM esportato dalla copia riletta coincide con l'ingresso; tutti i 200 campioni originali restano invariati. I pannelli file macOS sono nativi AppKit e asincroni; Windows/Linux usano wxFileDialog. Nella 0.4 i pannelli sono finestre indipendenti e al termine riattivano la finestra principale, per consentire il passaggio dal confronto al salvataggio senza conservare uno sheet sul documento. Le build intermedie hanno superato prove con percorsi completi, cartelle, annullamento, iCloud con spazi e nomi accentati; la copia ESX senza modifiche è identica all'originale. La segnalazione «Vai alla cartella» è chiusa: il pannello richiede l’attivazione dell’app e una finestra principale key, anche dopo l’avvio in background. Superati tre avvii e le prove di apertura, scelta WAV, cambio cartella, annullamento, salvataggio prima della chiusura e riapertura. Il WAV esportato dalla copia riletta coincide con l’originale; rinominando TEST-SEL cambiano soltanto gli otto byte del nome. Vedere ROADMAP.md per i dettagli. Queste prove sono distinte dal collaudo hardware.

Il file fornito dall'utente non è incluso nei sorgenti o nell'app distribuita. Le copie di collaudo restano nella directory di lavoro locale.

## Validazione 0.4

Passati 177 controlli automatici: 64 generali, 62 su WAV/importazione e 51 su sostituzione. Coprono mono/stereo, memoria e overhead dei blocchi, banco pieno, errori atomici, audio identico, cambi di frequenza, padding, reset di loop/stretch/slice, livello e byte riservati, cronologia mista con rinomine/importazioni, ramificazioni e punti di salvataggio.

Il controllo indipendente `tests/check_replacements.py` sostituisce un mono nella libreria reale e verifica tutti gli altri 199 campioni; prepara poi una base stereo e verifica anche la sostituzione stereo. Confronta PCM e padding, nomi, livelli, pattern, song, sezioni riservate, contatori, marker finali e risalvataggio identico. Gli export coincidono con i WAV di ingresso. Le sostituzioni incompatibili e la sovrascrittura dell’originale sono rifiutate. Il file fornito dall’utente resta invariato.

```sh
python3 tests/check_replacements.py --inspect build/esx-inspect --fixture file.esx
build/esx-inspect file.esx --replace nuovo.wav 000 copia.esx
build/esx-inspect file.esx --replace nuovo-stereo.wav 000S copia.esx
```

Collaudato su macOS il confronto con ascolto attuale/nuovo e stop, Annulla, Sostituisci, annulla/ripristina, salvataggio su copia e riapertura. Lo slot mono 000 conserva BD-1 e 134 assegnazioni, con il nuovo WAV a 22050 Hz di 1 secondo; lo slot stereo 000S conserva DEMO-ST e passa a 32000 Hz, 1,25 secondi. Un WAV mono nello slot stereo viene rifiutato senza modifiche. I file prodotti dalla UI superano il verificatore binario indipendente: rispettivamente 199 e 200 altri campioni invariati, sezioni non audio preservate, export stereo identico al PCM di ingresso e secondo salvataggio mono identico byte per byte. Durante l’automazione alcuni pannelli hanno richiesto l’attivazione esplicita della finestra prima della selezione; il collaudo non misura la qualità sonora percepita. Il collaudo hardware resta rimandato dall’utente; il collaudo interattivo UI/audio Windows/Linux resta aperto.

La build Preview macOS usa l’identificativo `local.openelectribe.editor.preview04` per convivere con i prototipi precedenti. Per riprodurla aggiungere `-DESX_BUNDLE_ID=local.openelectribe.editor.preview04` a CMake. Senza questa opzione resta l’identificativo standard del progetto.

## Validazione 0.5

Passati 246 controlli automatici: 64 generali, 62 su WAV/importazione, 51 su sostituzione e 69 sull’eliminazione. I nuovi controlli coprono selezioni duplicate, conferma delle assegnazioni, errori atomici, recupero di memoria e padding, slot stabili, batch annullabili in una sola operazione, eliminazione di tutti i campioni, ramificazioni della cronologia e riutilizzo degli slot. Reimportare in uno slot eliminato crea un campione nuovo, senza ereditare livello, slice o byte riservati del vecchio suono; Annulla recupera comunque l’esatto stato precedente.

Il controllo indipendente `tests/check_deletions.py` verifica sul file reale batch mono e misti mono/stereo, intestazioni dei campioni rimasti (eccetto gli indirizzi aggiornati), tutti i valori PCM, padding e flag dei blocchi, pattern/song/sezioni riservate, dati slice eliminati, contatori e marker finali. Verifica inoltre la riduzione esatta del file, il salvataggio/rilettura identico, la libreria completamente vuota con successiva reimportazione, gli errori senza output e la protezione del sorgente. Sono passati anche i confronti indipendenti di regressione per importazione e sostituzione.

Collaudo UI macOS completato su selezione singola, multipla e filtrata, anteprima, conferma dei pattern, Annulla, eliminazione, annulla/ripristina, memoria a zero dopo eliminazione totale e recupero con un solo Annulla. La copia con eliminati 000 e 001 si riapre dalla UI con 198 campioni: il verificatore binario indipendente conferma che tutti i 198 sopravvissuti sono invariati. Verificata anche eliminazione stereo di 000S, annulla/ripristina e salvataggio su copia: preservati tutti gli altri 200 campioni. Il sorgente iCloud resta invariato. Il collaudo hardware e quello interattivo UI/audio Windows/Linux restano da fare.

```sh
build/esx-inspect file.esx --delete-preview 000,011
build/esx-inspect file.esx --delete 011 copia.esx
build/esx-inspect file.esx --delete 000,000S copia.esx --allow-assigned
python3 tests/check_deletions.py --inspect build/esx-inspect --fixture file.esx
```

Senza `--allow-assigned`, la CLI rifiuta l’eliminazione di campioni presenti nelle assegnazioni dei pattern. Anteprima e CLI usano slot hardware, non indici della lista filtrata. La build Preview 0.5 usa `-DESX_BUNDLE_ID=local.openelectribe.editor.preview05` per convivere con le versioni precedenti.

## Validazione 0.6

Passati 334 controlli in cinque suite: 73 generali, 62 su WAV/importazione, 51 su sostituzione, 69 su eliminazione e 79 su copia/spostamento. I nuovi controlli coprono mono/stereo, riferimenti ripetuti in più parti e pattern, memoria PCM e overhead, errori atomici, slot incompatibili/occupati, consenso su destinazioni assegnate, metadati raw e slice, flag/padding, copie di importazioni e sostituzioni, rinomina/eliminazione/reimportazione di copie, catene di spostamenti, annulla/ripristina e punti di salvataggio. Riportare il campione allo slot originale o ricreare una copia identica al salvataggio ripristina lo stato non modificato.

I nove controlli aggiunti per il pannello documento verificano che la protezione del file di origine segua rinomina e spostamento, conservando contenuti, cronologia e punto di salvataggio, anche dopo un errore o attraverso alias.

Il verificatore indipendente `tests/check_transfers.py` confronta header, PCM, padding, flag e slice di ogni sopravvissuto; controlla i soli byte di assegnazione previsti, i contatori, i marker finali e la variazione esatta dello spazio. Gli otto casi includono mono, stereo con riferimenti ripetuti, parametri non banali e destinazioni già assegnate, ciascuno in copia e spostamento. Passati anche i sei verificatori precedenti per lettura/export, rinomina/salvataggio, importazione, sostituzione, eliminazione e percorsi Unicode.

Collaudo UI macOS completato: anteprima, Annulla, copia mono 000 → 198 (200 → 201 campioni), spostamento mono 000 → 198 con 675 assegnazioni aggiornate in 134 pattern, annulla/ripristina, salvataggi su copie distinte e riapertura del file spostato. Verificato il blocco del pulsante Copia per lo slot vuoto 000 già assegnato a 134 pattern: la spunta lo abilita, Annulla conserva la libreria. Sulla build finale verificati anche copia e spostamento stereo 000S → 001S di DEMO-ST a 48000 Hz, 96000 frame, con cronologia e salvataggio. Tutti e quattro i file prodotti dalla UI superano il confronto binario indipendente. Il file originale dell’utente resta invariato; il collaudo hardware è rimandato e le VM non sono state utilizzate per questa versione.

```sh
build/esx-inspect file.esx --copy-preview 000 198
build/esx-inspect file.esx --copy 000 198 copia.esx
build/esx-inspect file.esx --move-preview 000 198
build/esx-inspect file.esx --move 000 198 spostata.esx
# Solo per destinazioni vuote già assegnate:
build/esx-inspect file.esx --move 000 198 spostata.esx --allow-assigned-target
python3 tests/check_transfers.py --inspect build/esx-inspect --fixture file.esx
```

La Preview 0.6 usa `-DESX_BUNDLE_ID=local.openelectribe.editor.preview06` per convivere con le versioni precedenti.

## Verifica nelle VM UTM

Il 9 dicembre 2026 il progetto è stato compilato nella VM Kali Linux 2026.3 ARM64 con GCC 16.2.0, CMake 4.3.4 e wxWidgets GTK 3.2.12. Passate le quattro suite, per 246 controlli, e i tre confronti indipendenti di importazione, sostituzione ed eliminazione sul file reale da 200 campioni. La revisione finale del 10 dicembre è stata ricompilata nella stessa VM e supera anche lettura/export, salvataggio/rinomina e percorsi Unicode: sei verificatori indipendenti complessivi.

La prima prova di avvio grafico ha rilevato un SIGSEGV durante la conversione di una stringa di formato Unicode (`wxFormatString::AsWChar`). I formati usano ora `wxS` e le altre stringhe Unicode della UI conversioni esplicite da UTF-8, senza dipendere dalla codifica implicita del processo. Il controllo di regressione riproduce il crash con la vecchia build e verifica che quella corretta resti attiva per cinque secondi aprendo la fixture in locale C, senza errori su stderr. La stessa correzione compila anche su macOS.

```sh
# Da una sessione grafica Linux, con DISPLAY/XAUTHORITY già configurati:
python3 tests/check_gui_startup.py --app 'build/Open Electribe' --fixture file.esx
```

Il controllo di avvio termina soltanto la propria istanza di test. Non attesta uso interattivo di finestre e dialoghi, riproduzione audio o funzionamento sulla ESX-1. Queste prove restano aperte per Linux.

Il 10 dicembre 2026 il guest agent Windows è risultato raggiungibile. Compilazione nativa nella VM Windows 11 ARM64 (build 26100), con LLVM-MinGW Clang 23.1.7, CMake 4.5.1 e wxWidgets MSW 3.3.4 statico. Passate le quattro suite (246 controlli) e sei verificatori indipendenti: lettura/export del file reale, salvataggio/rinomina, importazione, sostituzione, eliminazione e percorsi Unicode. Gli strumenti sono portabili e confinati alla cartella di validazione, senza installazioni globali. I binari copiati nel pacchetto superano nuovamente suite e verificatori con il PATH limitato a Windows System32: non dipendono dalla cartella del compilatore. L’ispezione degli import DLL conferma soltanto dipendenze di sistema Windows/UCRT.

La prova sui percorsi con spazi, accenti, caratteri CJK ed emoji ha riprodotto un errore nella CLI Windows: `main` riceveva gli argomenti nella code page locale. La CLI usa ora `wmain`, convertendo gli argomenti UTF-16 in UTF-8 prima del motore condiviso; MinGW collega con `-municode`. Il vecchio binario fallisce il controllo, quello corretto lo supera. Aggiunte anche le risorse standard wxWidgets e il manifest Common Controls v6, PerMonitorV2 e asInvoker alla GUI Windows. La stessa revisione compila e supera le quattro suite e il controllo dei percorsi su macOS.

Il controllo di avvio Windows ha osservato il processo per cinque secondi nella sessione 0 del guest agent. Non dimostra che la finestra sia utilizzabile sul desktop dell’utente. Il controllo grafico di UTM continua ad andare in timeout: finestre, dialoghi e audio Windows/Linux sono quindi ancora da collaudare interattivamente. Il file originale ESX è invariato.

```sh
python3 tests/check_paths.py --inspect build/esx-inspect --fixture file.esx
```

Per compilare da una console Windows con CMake, Ninja e LLVM-MinGW nel PATH, usare la sorgente wxWidgets completa e percorsi con slash nei parametri CMake:

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DESX_WX_SOURCE=C:/deps/wxWidgets-3.3.4 -DCMAKE_C_COMPILER=aarch64-w64-mingw32-clang.exe -DCMAKE_CXX_COMPILER=aarch64-w64-mingw32-clang++.exe -DCMAKE_RC_COMPILER=aarch64-w64-mingw32-windres.exe -DCMAKE_EXE_LINKER_FLAGS=-static
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
```

## Riferimenti

Il formato è stato studiato attraverso il codice del progetto originale [Open Electribe Editor v1.2.0](https://github.com/skratchdot/open-electribe-editor/tree/v1.2.0), di skratchdot, che riporta intestazioni EPL 1.0. Questa implementazione usa un nuovo motore C++ e una nuova UI. wxWidgets è distribuito con la wxWindows Library Licence; i relativi avvisi sono allegati alla build.

## Prima anteprima audio dei pattern

Nella scheda Pattern, sopra l’elenco, **Play pattern / Stop pattern** avvia e ferma il pattern selezionato. **Loop**, attivo inizialmente, ripete il pattern; disattivandolo si ascolta un solo giro. Il contatore e il bordo arancione nella griglia seguono battuta e step dal clock audio. La griglia cambia pagina insieme al cursore finché mostra la battuta in riproduzione; se si passa a un'altra pagina resta lì, e riprende a seguire quando il cursore la raggiunge. La scelta Loop resta fissa durante l’ascolto.

L'ascolto continua durante le modifiche: step, note, parametri, campioni assegnati, marker nella scheda Campioni, Annulla/Ripristina e cambio di scheda si sentono subito, dallo stesso step. Selezionando un altro pattern l'ascolto passa a quello, sempre dallo stesso step (sulla ESX-1 il cambio avviene invece a fine pattern). Se cambia il tempo, la posizione resta sullo stesso step. Uno step aggiunto prima del cursore suona dal giro successivo, uno più avanti già in questo giro. Le parti che continuano a usare lo stesso suono non vengono interrotte (un cambio di livello o pan si sente subito); quelle il cui campione, regione o reverse è cambiato sfumano in 2 ms. Il playback si ferma con Stop, alla fine del giro singolo, aprendo o chiudendo una libreria e avviando l'ascolto di un campione o di una parte. Il Play non modifica la libreria né la cronologia.

Questa prima versione riproduce Drum, Keyboard, Stretch e la parte Slice con BPM, Beat, Length, Last step, swing delle parti abilitate, note (C4 = velocità originale), gate e legato Keyboard, roll, Amp EG ed EG Time, marker del campione, loop mono in avanti solo per le parti Keyboard (le parti Drum ignorano il loop e suonano one-shot, come da manuale p.41), reverse one-shot, start point, Play level, livello, pan e accent. Drum 6A/B e 7A/B si escludono; i campioni stereo su Drum 1/3 disabilitano la parte abbinata e conservano i due canali, sulle altre parti viene usato L. Le uscite 3/4 vengono incluse nel mix stereo. Una slice singola suona come one-shot la sua regione della tabella delle slice (All suona il campione intero); una slice che il campione non ha, o che esce dall'audio, resta muta, come i campioni mancanti. Quando una parte riparte o viene esclusa da 6A/B–7A/B mentre suona ancora, la voce precedente sfuma in 2 ms invece di interrompersi di colpo.

Roll (manuale p.42 e p.48): una parte con Roll attivo suona in ogni step 2, 3 o 4 colpi secondo il Roll Type del pattern, distribuiti in modo uniforme nella durata effettiva dello step, che lo swing allunga (step pari) o accorcia (step dispari). Sulle parti Keyboard ogni ripetizione riparte anche se il gate è lungo: il gate viene limitato all'intervallo del roll. Amp EG (manuale p.48; TABLE6/7: 0 = Gate, 1 = EG) parte con la nota e non riparte sulle note legate: Gate tiene il livello pieno e chiude dopo l'EG Time con una dissolvenza di 2 ms; EG decade in modo esponenziale fino a −60 dB all'EG Time. Sulle parti Keyboard la nota termina anche alla fine del gate.

Filtro (manuale p.49–50; TABLE6/7): LPF, HPF, BPF e BPF+ a due poli (12 dB/ottava), per voce e per canale, con un filtro a variabili di stato trapezoidale che resta stabile mentre il cutoff si muove. Cutoff 0–127 copre da 20 Hz a circa 20 kHz su scala esponenziale (10 ottave); Resonance porta la Q da 0,5 a 15. BPF ha guadagno unitario alla frequenza centrale; BPF+ somma la banda al suono originale. Un LPF a 127 o un HPF a 0 senza EG non cambia il suono e viene saltato. L'EG del filtro parte con la nota e non riparte sulle note legate (p.49): sposta il cutoff di EG Int (±63 copre tutta la scala) e torna al valore del knob in modo esponenziale entro l'EG Time, condiviso con l'Amp EG; EG Time 127 mantiene lo spostamento. Curve di cutoff, risonanza ed EG, distorsione con risonanza alta e inseguimento della tastiera non sono documentati da Korg e sono stime da confrontare con la ESX-1. Modifiche a cutoff, risonanza ed EG Int durante l'ascolto si sentono sulla voce che sta suonando.

Modulazione (manuale p.49; TABLE6/7: Saw/Square/Triangle/S&H/EG verso Pitch/Cutoff/Amp/Pan): ogni nota riavvia la modulazione, le note legate no (p.48). Gli LFO sono bipolari e partono dall'inizio del ciclo (Saw sale, Square parte in alto, Triangle parte da zero salendo); S&H tiene un valore casuale per ogni ciclo; EG scende linearmente da 1 a 0 in un ciclo, quindi l'effetto è massimo all'inizio della nota. Depth ±63 sposta il pitch di ±12 semitoni, il cutoff di ±63 (la parte passa per il filtro anche se è aperto), il pan da un lato all'altro e il livello da zero al doppio. Senza BPM Sync la velocità va da 0,1 a 30 Hz su scala esponenziale; con BPM Sync il ciclo va da 8/1 a 1/64 di nota intera in 20 passi uguali (8/1, 6/1, 4/1, 3/1, 2/1, 3/2, 1/1, 3/4, 1/2, 3/8, 1/3, 1/4, 3/16, 1/6, 1/8, 1/12, 1/16, 1/24, 1/32, 1/64). Le divisioni intermedie, le soglie, la portata della profondità, la curva della velocità libera e quale forma non riparte con la nota (il manuale lo indica con un'icona non leggibile nel testo) sono stime. EG→Amp con profondità +63 e velocità 127 è usato da 70 parti di fabbrica, spesso su tutte le Drum di un pattern (B.34): l'anteprima lo legge come un accento dell'attacco che dura 33 ms, non come un taglio del suono; è la lettura più incerta, da confrontare con la ESX-1.

Glide (p.48; solo Keyboard): una nota legata scivola dal pitch che sta suonando a quello nuovo, in modo lineare in semitoni; Glide Off cambia subito il pitch senza riattaccare. La durata segue il tempo del pattern: Glide 127 dura 4 step, i valori intermedi in proporzione (stima). Con Roll attivo le note ripartono sempre e il glide non si applica, come sulla ESX-1.

Motion sequence (manuale p.68–69): con la Motion della parte su TrigHold ogni nota prende il valore registrato sul suo step; con Smooth i parametri continui (Pitch, Cutoff, Resonance, EG Int, Level, Pan, EG Time, Mod Speed, Mod Depth) seguono la registrazione anche mentre la nota suona, passando in modo lineare dal valore di uno step a quello del successivo (dall'ultimo step al primo alla fine del giro). Come sulla ESX-1, Amp EG, Roll, Reverse, Filter Type, Mod Type, Mod Dest e BPM Sync restano per nota anche con Smooth; start point e glide agiscono comunque all'inizio della nota. Uno step senza valore mantiene l'ultimo valore registrato prima di lui, ripartendo dalla fine del pattern; una registrazione senza valori negli step che suonano viene ignorata, come una Motion Off. La motion del livello Accent vale per step. Le registrazioni degli effetti (FX Edit 1/2) aspettano gli effetti. L'interpolazione fra gli step è una stima: la ESX-1 registra il movimento dei knob con una risoluzione non documentata.

Effetti (manuale p.48 e p.51–55; TABLE11): una parte con FX Send attivo suona attraverso l'effetto scelto con FX Select; le parti sull'uscita 3/4 li ignorano. FX1, FX2 e FX3 sono processati in ordine: con FX Chain l'uscita di un effetto entra nel successivo (1→2, 2→3 o 1→2→3), altrimenti va all'uscita L/R. La motion di Edit 1/2 segue la registrazione in modo continuo, come Smooth (p.69), quando la Motion dell'effetto è attiva. Le code di riverbero e delay continuano durante le modifiche; cambiare il tipo di un effetto lo riparte da zero (p.54). Suonano tutti i 16 tipi, scritti come approssimazioni dei controlli descritti nel manuale:

- **Reverb** (mix mono): rete di comb e allpass in stile Freeverb; Time regola la dimensione della stanza, Level il suono riverberato aggiunto al diretto.
- **BPM Sync Delay** (stereo incrociato): ritardo di 1/64–1/1 di nota intera al tempo del pattern; l'eco di ogni lato torna sull'altro. Depth aumenta insieme livello delle ripetizioni e feedback (fino a 0,75). I tempi oltre 2 secondi sono dimezzati e quelli sotto 4 ms raddoppiati, come prevede il manuale per i limiti dello strumento (i limiti reali non sono documentati).
- **Mod Delay** (mix mono): lo stesso ritardo a tempo, con un LFO di 0,5 Hz che sposta il tempo di ±2 ms in direzioni opposte sui due lati.
- **Phaser** (stereo): sei stadi allpass spostati fra 200 e 3200 Hz da un LFO (Speed 0 lo ferma), sfasato di 90° fra L e R; Depth regola mix e feedback.
- **Compressor** (stereo, segue il lato più forte): Sens abbassa la soglia fino a −40 dB (rapporto 4:1) e aggiunge fino a +7,5 dB di guadagno; Attack da 0,2 a 100 ms, rilascio 150 ms.
- **Short Delay** (stereo incrociato): come BPM Sync Delay, con Time da 1 a 500 ms su scala esponenziale.
- **Grain Shifter** (mix mono): a ogni intervallo della tabella del manuale (da 128 step a 1/10 di step secondo Speed) copia l'ultima grana dell'ingresso e la ripete fino al campionamento successivo. La grana dura al massimo uno step e metà dell'intervallo, meno con Speed più alto; Balance la mescola al suono diretto.
- **Cho/Flg** (stereo): ritardo breve mosso da un LFO (Speed 0 lo ferma), sfasato fra L e R; Depth passa da chorus (15 ms, senza feedback) a flanger (2 ms, feedback forte).
- **Ring Mod** (stereo): il suono moltiplicato per una sinusoide da 20 Hz a circa 14 kHz (OSC Freq); Balance con il suono diretto.
- **Talking Mod** (mix mono): tre filtri passa-banda sulle formanti delle vocali a-e-i-o-u (Formant passa dall'una all'altra), spostate fino a un'ottava da Offset.
- **Pitch Shifter** (mix mono): ±2400 cent (64 = nessuno) con due letture che scorrono in una finestra di 50 ms e si incrociano; Balance con il suono diretto.
- **Distortion** (mix mono): saturazione morbida con guadagno da 1 a 100 volte; Level regola l'uscita fino a metà del fondo scala.
- **Decimator** (stereo): Freq tiene ogni campione da 1 a 64 frame, Bit riduce da 16 a 1 bit; con pochi bit un suono debole può sparire, come avverte il manuale.
- **EQ** (stereo): shelving a 200 Hz e 5 kHz, ±15 dB per −63…+63.
- **LPF** e **HPF** (stereo): filtro risonante con le curve di cutoff e risonanza del filtro delle parti.

Korg non documenta la durata dell'EG Time: l'anteprima usa una curva esponenziale da 10 ms (0) a circa 5 s (126), mentre 127 lascia suonare il campione intero. 127 è il valore delle parti di fabbrica in 802 casi su 1474, quasi tutti Gate. Il decadimento dei colpi del roll, l'effetto dell'accent sul roll e la durata reale dell'EG vanno confrontati con la ESX-1.

La tabella delle slice (0x1b4200, 16 byte per slice) è ricostruita dai dati di fabbrica e dal firmware stock SD: +0 inizio, +4 punto della coda ripetuta relativo all'inizio, +8 fine relativa e +12 rapporto di ampiezza della coda in Q16. Lo [studio emulato](docs/slice-fields.md) rigenera esattamente i tre campi di 637 delle 638 slice factory e documenta l'eccezione. Nel percorso Slice il firmware usa anche +8 più uno come dimensione; l'API attuale lo interpreta ancora come numero di frame. L’editor ora ricalcola i metadati delle regioni modificate, mantenendo i confini scelti; i due metadati della coda non sono ancora riprodotti dal nostro renderer. Restano da verificare la semantica completa dei confini e il comportamento sulla ESX fisica.

Parte Slice (manuale p.30 e p.41): ogni step acceso suona la slice che corrisponde alla posizione dello step; dove non c'è una slice lo step resta muto. Korg non documenta come una slice sia legata al suo step: l'anteprima legge nel byte 39 dell'intestazione mono il numero di step coperti dal campione (per lo più Stretch step + 1) e associa ogni slice allo step più vicino al suo inizio (inizio × step ÷ durata, arrotondato). Con questa lettura il 89,6% degli step accesi delle parti Slice di fabbrica (5501 su 6142) cade su una slice; se due slice cadono sullo stesso step suona la prima. Gli step si contano dall'inizio del pattern e si ripetono ogni «step del campione» (una frase di una battuta si ripete in ogni battuta). La parte suona one-shot come una Drum, con pitch, start point (dentro la slice), reverse, roll, accent e Amp EG. Non sono riprodotti il rimappaggio degli step quando il Beat del pattern è diverso da quello della frase e l'esempio «Last Step non specificato» del manuale. Alcuni pattern di fabbrica suonano poco o niente, per esempio B.58 (GtrLP-2, nessuno dei 10 step su una slice) e A.20 (Voice-8); vanno confrontati con la ESX-1.

È un’anteprima software: livello e pan usano curve semplici, l’accent attenua i colpi deboli fino al 50%, il pitch Drum interpola i punti della tabella del manuale Korg (p.47); non è una misura della fedeltà sonora allo strumento. Non sono ancora riprodotte la parte Audio In e le Song.

Parti Stretch (manuale p.31 e p.46): un campione con Stretch step attivo, assegnato a Stretch 1 o 2, dura sempre quei sedicesimi al tempo del pattern, dal marker Inizio al marker Fine, e mantiene l'altezza. Nei 50 campioni Stretch di fabbrica il valore memorizzato + 1 è il numero di sedicesimi e dà tempi originali tondi (DrumLP-4 100,0 BPM, PercLP-3 135,0). Ogni step riparte da start point e suona one-shot come una Drum (il loop è ignorato); lo step successivo della stessa parte la interrompe. Il Pitch cambia l'altezza senza cambiare la durata; reverse, roll, Amp EG, filtro, modulazione, motion ed effetti funzionano come sulle Drum. Un campione stereo su Stretch 1 suona in stereo e rende muta Stretch 2; un campione senza Stretch step non suona su queste parti. Korg non documenta il metodo: l'anteprima usa due grani da 40 ms sovrapposti a metà, allineati per somiglianza (WSOLA) entro 10 ms per non creare battimenti sui suoni intonati; al tempo originale e con Pitch al centro il campione suona identico. Nei pattern di fabbrica suonano 228 parti Stretch, stirate da 0,26× a 2,3×: rispetto alla ESX-1 possono cambiare transienti, ripetizioni dei colpi e timbro dei suoni allungati.

Valve Force (manuale p.42): sulla ESX-1 la valvola si regola con la manopola TUBE GAIN, che non è salvata nel file. Il cursore «Tube» accanto a Loop la imita da 0 a 10 solo per la sessione: 0, la posizione abituale, lascia il suono intatto; salendo l'anteprima applica una saturazione asimmetrica che arrotonda i picchi e raddoppia al massimo i suoni deboli, con il cambio di valore ammorbidito in 20 ms e un filtro anti-continua a 10 Hz. Come sulla ESX-1 riguarda solo l'uscita L/R, dopo gli effetti; le parti sull'uscita 3/4 restano pulite. È una saturazione software, non una misura della valvola dello strumento.

Il motore C++ `pattern_playback.*` prepara una copia autonoma dei dati e del PCM e produce stereo float senza accessi al documento, allocazioni o I/O nel rendering. Il tempo mantiene le frazioni di frame fra i giri. Su macOS `pattern_audio_macos.mm` alimenta un `AVAudioSourceNode` continuo. Il fallback wx renderizza un giro su file temporaneo: non garantisce continuità delle code fra i giri e non è stato collaudato su Windows/Linux.

Test del motore, senza dispositivo audio: `build/esx-playback-tests`. Con fixture e destinazione WAV si possono preparare tutti i 256 pattern e renderizzare due giri di uno slot (indice 0–255):

```sh
build/esx-playback-tests file.esx 0 anteprima.wav
```

Con `ESX_BUILD_GUI_TESTS=ON`, su macOS `build/esx-pattern-audio-tests` verifica anche avvio, clock del dispositivo, loop, stop, fine, riavvio e sostituzione del playback.

## Selezione e appunti dei blocchi di step

Nel sequencer Pattern, **Maiusc+trascinamento** seleziona un rettangolo di step su più righe. **Maiusc+clic** estende la selezione dal cursore; **Maiusc+frecce** la estende anche fra battute, saltando gli step mascherati. Maiusc+Pagina su/giù estende alla battuta precedente/successiva. Le celle selezionate hanno un bordo viola e le battute coinvolte sono sottolineate. Il contatore «Blocco» mostra righe e step; il cursore audio non cambia pagina durante la selezione.

Con il focus sulla griglia, **Cmd/Ctrl+C**, **X** e **V** copiano, tagliano e incollano il blocco; i comandi sono anche nel menu Modifica e nel menu contestuale. **Cmd/Ctrl+A** seleziona tutti gli step attivi, **Canc/Backspace** cancella i trigger selezionati, **Esc** deseleziona. Il menu contestuale permette anche di selezionare la battuta di tutte le parti. Senza selezione esplicita, il blocco è la singola cella del cursore.

Per scegliere la destinazione senza cambiare uno step, usare **Alt+clic** o le frecce. Anche il primo clic normale dopo una selezione posiziona soltanto il cursore. Incolla parte dall’angolo superiore sinistro della selezione, oppure dal cursore, e seleziona il risultato. Gli appunti sono interni all’app, distinti da quelli di parti/pattern/campioni, e restano disponibili cambiando pattern o libreria.

Il blocco contiene stato, nota e gate, comprese le note e i gate conservati dagli step spenti. Sono compatibili fra loro le righe con soli trigger (Drum, Stretch, Slice, Accent); Keyboard richiede Keyboard e Audio In richiede Audio In. L’intero incolla viene rifiutato se una riga non è compatibile o il blocco non entra: nessun troncamento né aumento automatico della Lunghezza. Gli step mascherati da Last step vengono saltati sia in copia sia in incolla e restano invariati. Ogni Taglia, Cancella o Incolla è un solo passo di Annulla; Taglia/Cancella spengono i trigger conservando note e gate. Le assegnazioni dei campioni, i parametri delle parti e le motion sequence restano quelli della destinazione. Le modifiche arrivano al playback in corso tramite il normale aggiornamento del pattern.

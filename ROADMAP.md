# Stato e prossimi passi

Aggiornato il 14 dicembre 2026.

## Motore audio e ricerca sul formato

Decisione dell’utente: mantenere il motore interno; nessuna integrazione
dell’emulatore nell’editor. Lo spike rimane separato. Usare NewTribe-SX soltanto
per documentare informazioni sconosciute, secondo [questa procedura](docs/emulator-research.md).
Le osservazioni in emulazione non sostituiscono il collaudo hardware.

## Campi slice studiati con firmware stock ed emulatore

- [x] Documentati +4 (punto relativo della coda) e +12 (rapporto Q16), con
  rigenerazione esatta di 637/638 regioni factory, 40 acquisizioni e 92 verifiche.
  [Risultati, eccezione e conseguenze per l'editor](docs/slice-fields.md).
- [ ] Qualificare i confini +8/+1, la legge DSP completa e i casi non coperti;
  confermare i campi slice sulla macchina fisica prima di modificare il modello.

Esistono già prove MIDI/audio sulla ESX-1 nel branch `claude` (`6deed44`),
relative ad accordatura, inviluppi, filtri e mixer. Vanno riutilizzate come
riferimento; non equivalgono alla verifica di tutti i file campione elencati sotto.

## Collaudo hardware da fare

Il collaudo sulla ESX-1 è rimandato su richiesta dell'utente: non è disponibile ora e non blocca lo sviluppo.

- [ ] Caricare una copia della libreria di test 0.2 dopo aver salvato i dati presenti sullo strumento.
- [ ] Verificare che il campione 000 sia chiamato TEST-BD1, con suono e assegnazioni invariati.
- [ ] Verificare una libreria con un campione stereo reale: canali, durata, intonazione e ascolto.
- [ ] Verificare gli ESX generati dall’importazione WAV 0.3 e dalla sostituzione 0.4 sullo strumento, inclusi intonazione, loop/stretch/slice e pattern assegnati.

- [ ] Verificare sulla ESX-1 le copie 0.5 con eliminazione mono/stereo, riferimenti a slot vuoti e reimportazione negli slot liberati.

- [ ] Verificare sulla ESX-1 le librerie 0.6 con copia e spostamento mono/stereo, inclusi loop/stretch/slice, nuovo slot e assegnazioni dei pattern.

I confronti binari e i test audio eseguiti sul computer non costituiscono un collaudo hardware. Fino alla prova fisica, la compatibilità delle librerie modificate resta verificata soltanto tramite file e software.

## Sviluppo

- [x] 0.1: apertura ESX, ascolto ed esportazione WAV.
- [x] 0.2: rinomina, annulla/ripristina e salvataggio su copia verificata.
- [x] 0.3: motore di importazione WAV mono/stereo negli slot liberi, capacità e cronologia; verifiche automatiche completate.
- [x] 0.3: collaudo macOS di apertura, importazione stereo, riproduzione, annulla/ripristina, salvataggio, rilettura ed esportazione WAV.
- [x] Selettore macOS: pannelli AppKit asincroni; nella 0.4 finestre indipendenti con ritorno alla finestra principale. Apertura, selezione WAV, salvataggi successivi e riapertura verificati.
- [x] 0.4: motore di sostituzione mono/mono e stereo/stereo, stesso slot e riferimenti, nome/livello conservati, reset marker dipendenti, memoria e cronologia; 51 nuovi controlli passati.
- [x] 0.4: verifica indipendente sul file reale di sostituzione mono e stereo, preservazione degli altri campioni e dei dati non audio, export e risalvataggio.
- [x] 0.4: collaudo macOS dalla UI di confronto, ascolto attuale/nuovo e stop, Annulla, Sostituisci mono/stereo, rifiuto mono/stereo incompatibili, annulla/ripristina, salvataggio, riapertura ed export; verifica binaria indipendente dei file prodotti.
- [x] 0.5: eliminazione singola/multipla mono/stereo con anteprima, conferma delle assegnazioni, slot stabili, annulla/ripristina per batch e salvataggio su copia; 69 nuovi controlli e collaudo UI macOS completati.
- [x] 0.6: copia/spostamento singoli verso slot liberi mono/stereo, conservazione integrale dei metadati, anteprima, consenso delle destinazioni assegnate, rimappatura dei riferimenti e cronologia atomica; 79 nuovi controlli, confronto binario e collaudo UI macOS completati.
- [x] Copia/spostamento multipli, scambio fra slot occupati e appunti dei campioni (anche fra librerie).
- [x] Titolo documento nativo macOS: icona, percorso con Cmd+clic e indicatore delle modifiche; titolo standard con asterisco su Windows/Linux.
- [x] Pannello nativo macOS per nome, tag Finder e posizione, coordinato con il salvataggio su copia e la protezione del file spostato.
- [x] Interpretazione dei valori Stretch step 128–254 come Off (byte con segno), con byte conservato. Da confermare sullo strumento.
- [x] Build e test automatici Kali Linux ARM64: 246 controlli e sei verificatori indipendenti passati sulla revisione finale; corretto il crash di avvio Unicode su wxGTK e verificata la regressione in locale C.
- [ ] Collaudo interattivo UI/audio Linux.
- [x] Build e test automatici Windows 11 ARM64: 246 controlli, sei verificatori indipendenti e smoke di processo in sessione 0; corretti i percorsi Unicode della CLI e incluse risorse/manifest nativi wxMSW.
- [ ] Collaudo interattivo UI/audio Windows. Il controllo grafico di UTM attualmente va in timeout.
- [ ] Build e collaudo su architetture Intel/x86_64, non coperte dalle VM ARM64.
- [x] 0.7: elenco/ispettore Pattern, ricerca e banchi, nome/BPM, assegnazione campioni alle parti, ascolto e collegamento alla scheda Campioni, cronologia comune e salvataggio su copia verificato.
- [x] Clipboard e gestione Pattern/Parti: copia/taglia/incolla/inizializzazione di pattern (4280 byte) e parti compatibili (Drum, Keyboard, Stretch, Slice), copia/spostamento/scambio pattern con aggiornamento dei riferimenti nelle Song attive, scambio parti, menu `Pattern`, comandi `Modifica` contestuali al focus e menu di tasto destro.
- [x] Lunghezza e parametri del pattern: beat, last step, swing, roll type, catena FX, scala e nota centrale dell’arpeggiatore.
- [x] Maschere per parte del pattern (mute, swing, uscita L/R–3/4, accent) secondo la MIDI Implementation Korg; pattern in modalità Solo con mute in sola lettura.
- [x] Griglia degli step per Drum, Stretch, Slice, Audio In e Accent (128 step in 8 battute); le righe Keyboard, inizialmente in sola lettura, sono ora modificabili con l’editor delle note.
- [x] Editor delle note Keyboard (nota e gate) e gate Audio In.
- [x] Parametri di suono delle parti (filtro, livello, pan, pitch/glide, inviluppo, modulazione, mandata FX, motion) per tutte le 16 righe.
- [x] Effetti del pattern FX1–FX3: tipo, Edit 1/2 con i nomi della ESX-1, interruttore della motion sequence.
- [x] Motion sequence: visualizzazione e modifica dei valori delle registrazioni esistenti.
- [x] Creazione ed eliminazione delle registrazioni di motion sequence.
- [x] Numero di slice delle parti Drum e Keyboard.
- [x] Editor delle Song: nome, tempo, Tempo lock, Mute hold, song successiva, posizioni con pattern e trasposizione; inserimento, eliminazione e spostamento delle posizioni con i loro eventi.
- [x] Impostazioni globali: generale, MIDI, note delle parti, mappa dei control change, Pattern Set.
- [x] Anteprima audio dei pattern Drum/Keyboard/Stretch/Slice, effetti, motion e Tube.
- [x] Playback delle Song, catene e relativi eventi registrati (prima versione).

## Collaudo UI 0.3

Eseguito dopo l'autorizzazione dell'utente all'avvio e al controllo della build locale. I pannelli file macOS usano AppKit direttamente; Windows e Linux conservano wxFileDialog.

Aperta la libreria da 200 campioni, importato un WAV stereo a 48 kHz di 2 secondi nello slot 000S con nome DEMO-ST, avviata la riproduzione e verificati annulla/ripristina e stato modificato. La copia ESX salvata dalla UI è stata riaperta anche con il pulsante Apri: 201 campioni, 200 mono e 1 stereo. Il WAV esportato dalla copia riletta ha parametri e PCM identici al WAV di ingresso. Tutti i 200 campioni originali e i dati non audio sono preservati. Il collaudo UI non copre ancora Windows/Linux.

Il selettore macOS usa beginSheetModalForWindow con callback, senza runModal, cicli wx annidati o wxWindowDisabler (che su Cocoa crea un’altra sessione modale). Prima di presentare il pannello richiede l’attivazione dell’app e rende key la finestra principale: questo ha risolto lo stato Apri/Salva disabilitato riprodotto quando l’automazione invocava comandi nell’app avviata in background. I comandi da pulsanti/menu sono differiti; la chiusura e il cambio libreria attendono l’esito dell’eventuale salvataggio, compreso l’annullamento. I callback non sono invocati se la finestra proprietaria è stata distrutta.

Collaudo finale superato sulla stessa build dopo tre avvii: apertura di un nome accentato, percorso iCloud con spazi, riapertura della copia dal comando Apri da tastiera; «Vai alla cartella» con percorso completo o cartella e selezione da tastiera; annullamento di Apri; scelta WAV e annullamento dell’importazione. Verificati anche Salva prima di chiudere (Annulla mantiene la libreria modificata; Salva scrive la copia e chiude), riapertura del risultato ed esportazione WAV. La copia con TEST-SEL ha esattamente otto byte diversi, tutti nel nome dello slot 000; tutto l’audio e gli altri dati sono identici all’originale. Il WAV esportato dalla copia riletta coincide con l’audio originale. Il file iCloud fornito dall’utente è invariato. La segnalazione sul selettore è chiusa; il collaudo hardware e Windows/Linux restano da fare.

Sono passati 126 controlli automatici del motore. Il confronto indipendente sul file reale verifica tutti i 200 campioni preesistenti, importazione mono/stereo, PCM, padding, pattern, song, sezioni riservate, contatori e marker finali. Il file originale resta invariato.

## Collaudo UI 0.4

Completato il 9 dicembre 2026 con la build arm64 e identificatore distinto `local.openelectribe.editor.preview04`, per evitare conflitti con le altre versioni locali.

- Mono: sostituito lo slot 000 BD-1 (32000 Hz, 8488 frame) con un WAV mono a 22050 Hz di 22050 frame. Conservati nome, livello, conteggio di 200 campioni e 134 assegnazioni; verificati annulla/ripristina e titolo modificato. La copia salvata dalla UI è stata riaperta; un secondo salvataggio dalla UI è identico byte per byte. Il verificatore indipendente conferma i 199 altri campioni invariati.
- Stereo: aperta dalla UI la copia 0.3 da 201 campioni; un WAV mono per 000S è stato rifiutato senza modifiche. Sostituito DEMO-ST con un WAV stereo a 32000 Hz, 40000 frame (1,25 s). Verificati ascolti del confronto e stop senza errori, annulla/ripristina, conteggi e nome, salvataggio, riapertura dal pannello Apri ed export. Il PCM esportato coincide con l’ingresso e i 200 altri campioni sono invariati. Annulla nel confronto mantiene lo stato salvato.
- I file prodotti superano anche i controlli su marker, slice, padding, indirizzi, dati non audio, contatori e marker finali. L’originale iCloud ha SHA-256 invariato. La prova non attesta ascolto soggettivo, funzionamento sullo strumento o sulle altre piattaforme.

Nel passaggio confronto→salvataggio i pannelli come sheet hanno impedito l’apertura del comando successivo. Nella 0.4 i pannelli AppKit usano `beginWithCompletionHandler`, senza sessioni modali wx, e al termine rendono nuovamente key la finestra principale. Dopo la correzione sono riusciti salvataggi successivi, cambio libreria, selezione WAV, messaggio di incompatibilità, confronto, riapertura ed export nella stessa sessione. Nell’automazione alcuni pannelli hanno richiesto un’azione esplicita Raise prima della selezione; restano da verificare le differenze di comportamento sulle altre versioni macOS.

## Collaudo UI 0.5

Completato il 9 dicembre 2026 con identificatore Preview distinto `local.openelectribe.editor.preview05`. Selezionati gli slot 000 e 001 con Maiusc+freccia: anteprima di 0,100 MiB audio e 102,64 KiB nel file, con 145 pattern unici coinvolti. Il pulsante Elimina resta disabilitato finché non viene confermata la permanenza dei riferimenti a slot vuoti. Annulla mantiene libreria e selezione; applicare passa da 200 a 198 campioni, con slot iniziale 002. Un solo annulla/ripristina recupera o rimuove entrambi i campioni e ripristina lo stato modificato corretto. La copia ESX salvata si riapre dalla UI con 198 campioni, tutti verificati indipendentemente.

Verificati eliminazione singola di 011 senza assegnazioni e relativo Annulla; ricerca BD- con Seleziona visibili limitato ai 19 risultati; selezione di tutti i 198 campioni, eliminazione totale, memoria zero e comandi di campione disabilitati; recupero dell’intera libreria con un solo Annulla. Sulla build finale verificati anche eliminazione stereo di 000S da una copia a 201 campioni, annulla/ripristina e salvataggio su un nuovo file a 200 campioni. Il verificatore indipendente conferma 200 sopravvissuti invariati, 160040 byte recuperati e i metadati dello slot eliminato vuoti.

Sono passati 246 controlli automatici nelle quattro suite e i confronti indipendenti di eliminazione, importazione e sostituzione. L’originale iCloud ha SHA-256 invariato. Nessuna di queste prove sostituisce il collaudo fisico sulla ESX-1, rimandato dall’utente.

## Ripresa test nelle VM UTM

Dopo il riavvio richiesto dall’utente, entrambe le VM sono risultate accese. Kali ha mantenuto le dipendenze installate; i file temporanei sono stati ritrasferiti in una cartella persistente. Build limitata a due processi. Verificati GCC 16.2.0, CMake 4.3.4 e wxGTK 3.2.12; quattro suite e tre verificatori indipendenti passati. Il crash all’apertura della fixture è stato localizzato con GDB nella conversione dei formati Unicode e corretto nella UI; il vecchio binario fallisce il nuovo controllo di avvio, quello corretto lo supera in locale C. Correzione ricompilata anche su macOS.

La prova di avvio non equivale al collaudo interattivo UI/audio Linux. Il 10 dicembre il guest agent Windows è diventato raggiungibile: build nativa ARM64 con LLVM-MinGW Clang 23.1.7, CMake 4.5.1 e wxMSW 3.3.4 statico; quattro suite (64 + 62 + 51 + 69 controlli) e sei verificatori indipendenti passati sul file reale. Il controllo di regressione dei percorsi Unicode fallisce sulla prima CLI e passa dopo la conversione UTF-16 → UTF-8 tramite wmain. Verificati anche risorse wxWidgets e manifest Common Controls v6 / PerMonitorV2 / asInvoker. La revisione compila e supera suite e prova dei percorsi anche su macOS.

Lo smoke Windows verifica soltanto che il processo resti attivo per cinque secondi nella sessione 0 del guest agent. Finestre, dialoghi e audio sul desktop utente non sono stati verificati. Il controllo grafico UTM continua ad andare in timeout, anche con una nuova sessione di automazione. Il pacchetto Windows supera suite e sei verificatori anche fuori dalla cartella di build, con il solo Windows System32 nel PATH; gli import DLL sono di sistema. Il collaudo interattivo Windows/Linux e quello hardware restano aperti; il file originale resta invariato.

## Ridimensionamento della finestra

Il 10 dicembre 2026 il minimo della finestra principale è stato ridotto da 1080 × 820 a 760 × 520 unità logiche. Aggiunti scorrimento indipendente dei dettagli, ricerca/filtro e selezione disposti in verticale nelle liste strette, testi ellittici e modalità compatta senza intestazione decorativa nelle finestre basse. Il layout ampio viene ripristinato ingrandendo la finestra.

Compilazione macOS e verifica interattiva locale completate con la libreria reale da 200 campioni: finestra ridotta tramite il comando macOS Top Left, sette righe visibili nell’elenco, barra dei dettagli da inizio a fine con Rinomina/Sostituisci raggiungibili, ricerca BD-19 con un risultato, apertura e annullamento della rinomina, schede Pattern e Song, ingrandimento con ritorno di intestazione e filtri affiancati. La libreria non è stata modificata. Le prove multipiattaforma sono sospese su richiesta dell’utente.

## Collaudo 0.6

Completato il 10 dicembre 2026 sul Mac. Cinque suite, 325 controlli (79 nuovi), sette verificatori indipendenti e otto casi di copia/spostamento sul file reale. Metadati raw, parametri, slice, flag, padding e PCM sono conservati. Nel caso mono 000 → 198 lo spostamento aggiorna 675 assegnazioni in 134 pattern; la copia mantiene i riferimenti su 000. Verificati anche destinazioni già assegnate, errori atomici, spazio insufficiente per padding/intestazioni, copie di campioni importati o sostituiti, catene di spostamenti, cronologia mista e stato pulito quando i byte tornano identici al salvataggio.

Nella UI verificati anteprima e Annulla, applicazione di copia/spostamento mono e stereo, consenso obbligatorio per destinazioni assegnate, annulla/ripristina, salvataggi su copie e riapertura del risultato mono. Quattro file UI verificati indipendentemente: 200 sopravvissuti nella copia mono, 199 nello spostamento mono; 201 nella copia stereo e 200 nello spostamento stereo. Stereo DEMO-ST: 48000 Hz, 96000 frame e canali invariati. Il file originale dell’utente è invariato. Le prove nelle VM restano sospese su richiesta dell’utente; il collaudo hardware resta rimandato.

## Posizionamento iniziale della finestra

Il 10 dicembre 2026 eliminata la combinazione dimensione iniziale fissa 1380 × 900 e centratura non vincolata allo spazio utile, che poteva lasciare la barra del titolo sopra lo schermo. L’avvio usa l’area utile del monitor, un margine di sicurezza e dimensioni limitate allo spazio disponibile; un secondo controllo dopo Show corregge eventuali assestamenti nativi. Le coordinate rispettano anche l’origine del monitor e il minimo viene limitato all’area disponibile per schermi piccoli. I movimenti successivi dell’utente non vengono intercettati.

Compilazione e apertura della build corretta verificate sul Mac con il file reale. La barra del titolo è presente nello screenshot e l’altezza di avvio è ridotta rispetto alla vecchia finestra fissa. Non eseguite nuove prove nelle VM né su altre configurazioni di monitor. Nessun dato della libreria modificato.

## Informazioni della libreria nel footer

Il 10 dicembre 2026 spostati nome del file, indicatore delle modifiche, conteggi mono/stereo e versione dall’area superiore alla barra di stato nativa in basso. I messaggi delle operazioni sono conservati nel tooltip della barra. Rimossa anche la riga superiore dei conteggi, recuperando spazio per i campioni.

Compilazione macOS e verifica visiva con ESX-Factory-Data.esx completate: nome, 200 campioni mono e versione 0.6 compaiono nei tre campi inferiori. Nessun dato della libreria modificato; il motore ESX non è cambiato e le suite core non sono state ripetute.

Su richiesta successiva il nome del file è stato rimosso dal footer, perché già presente nel titolo della finestra. La barra usa due campi: conteggi a sinistra e versione a destra. Ricompilazione macOS completata; il titolo e il motore ESX restano invariati.

## Titolo documento nativo macOS

Il 10 dicembre 2026 associato il file reale alla barra del titolo tramite SetRepresentedFilename e aggiornato lo stato nativo con OSXSetModified. Il titolo macOS mostra il solo nome del file; Windows/Linux conservano il nome dell’app e l’asterisco. Il percorso passa alla destinazione dopo il salvataggio di una copia. Disattivati i messaggi di aiuto automatici dei menu nel footer per mantenere visibili i conteggi.

Compilazione e collaudo UI macOS completati: icona e URL del file presenti, menu del percorso aperto con Cmd+clic, rinomina di un campione con indicatore nativo, annulla/ripristina e salvataggio di una copia con titolo/URL aggiornati. Dopo la correzione verificati nuovamente il menu del percorso, la rinomina e l’annullamento: i conteggi del footer rimangono visibili. Il confronto binario della copia salvata rileva soltanto gli otto byte del nome di prova TITLE-06; il file di partenza è invariato. Nessuna nuova prova nelle VM o sullo strumento. Il pannello completo di TextEdit resta da implementare.

## Pannello documento completo macOS

Il 10 dicembre 2026 integrato il pannello di NSDocument con nome, tag Finder e posizione, accessibile dalla freccia del titolo. Aggiunti Rinomina/Sposta libreria nel menu File macOS. La finestra e le modifiche ai campioni restano gestite da wxWidgets e dal motore ESX; AppKit gestisce il percorso e i metadati. I salvataggi dei metadati conservano i byte già presenti sul disco e non salvano le modifiche ai campioni. Il completamento dei metadati precede chiusura, apertura di un’altra libreria e Salva copia. Lo spostamento non sostituisce destinazioni esistenti e aggiorna la protezione del file di origine, conservando dati, stato e cronologia.

Collaudo locale su copie del file reale: pannello completo, rinomina con spazi e accenti, tag Finder, selettore della posizione e spostamento, rinomina con modifiche pendenti, annulla/ripristina prima e dopo Salva copia, pannello aggiornato sulla copia e annullamento della chiusura con modifiche non salvate. Verificati su disco i tag Audio e Progetti dopo la chiusura; il file taggato mantiene tutti i byte originali anche dopo aver modificato un campione in memoria. Il file rinominato/spostato è identico al file iniziale e la copia salvata differisce soltanto negli otto byte PANEL-06. Passate cinque suite per 334 controlli, inclusi nove nuovi controlli di protezione e cronologia dopo lo spostamento dell’origine. Nessuna nuova prova nelle VM o sulla ESX-1.

## Memoria al centro del footer

Il 10 dicembre 2026 spostato il gruppo Memoria campioni nella barra di stato inferiore, centrato rispetto all’intera finestra fra conteggi e versione. Rimossa la riga separata precedente. Nelle finestre strette il gruppo usa una barra più corta e la durata abbreviata; il tooltip conserva il testo completo in secondi mono equivalenti.

Compilazione e verifica visiva macOS con il file reale completate nei layout ampio e compatto, riducendo la finestra con il comando nativo Top Left. Visibili barra e valore 207,4 / 285,3 s, centrati e senza sovrapposizioni ai conteggi o alla versione. Nessuna modifica ai dati ESX; suite core e prove multipiattaforma non ripetute per questa modifica di layout.

## Conteggi nel filtro campioni

Il 10 dicembre 2026 spostato il contatore dei risultati nelle quattro voci del filtro accanto alla ricerca: Tutti i campioni (N), Mono (N), Stereo (N), Senza assegnazioni (N). I numeri rispettano la ricerca corrente e si aggiornano con la libreria, conservando il filtro selezionato. Rimossi contatore separato e guida alla multiselezione sotto l’elenco; conservato Seleziona visibili.

Compilazione e verifica UI macOS completate sulla libreria di prova mono/stereo: conteggi 201/200/1/5 confrontati con la CLI, filtro Stereo con il solo DEMO-ST, ricerca BD-19 con conteggi 1/1/0/0 e passaggio a Mono (1) senza perdere la ricerca. Verificata visivamente la rimozione dei testi. Nessuna modifica ai dati ESX; suite core e prove multipiattaforma non ripetute per questa modifica dell’interfaccia.

## Memoria a sinistra nel footer

L’11 dicembre 2026 rimosso il riepilogo dei campioni dal footer e spostato al suo posto l’indicatore della memoria, allineato a sinistra. La versione resta a destra; i conteggi rimangono nel filtro dei campioni. Il gruppo della memoria si abbrevia solo quando lo spazio disponibile lo richiede.

Compilazione e verifica visiva sul Mac completate con ESX-Factory-Data.esx: memoria 207,4 / 285,3 s a sinistra e versione a destra, senza riepilogo dei campioni nel footer. Nessun dato ESX modificato; suite core e prove multipiattaforma non ripetute per questa modifica di layout.

## Rimozione del pulsante Seleziona visibili

L’11 dicembre 2026 rimosso il pulsante Seleziona visibili e la relativa riga sotto l’elenco, recuperando spazio per i campioni. Seleziona tutto resta nel menu Modifica e con Cmd/Ctrl+A quando l’elenco ha il focus. Modifica limitata all’interfaccia; verifiche: compilazione macOS e controllo del diff, senza ripetere suite core o prove nelle VM.

## Comandi WAV ed eliminazione nel menu Modifica

L’11 dicembre 2026 rimossi dalla pagina Campioni i pulsanti Importa WAV, Esporta WAV ed Elimina campioni. Le tre voci sono raccolte nel menu Modifica; importazione ed esportazione sono state spostate dal menu File, senza duplicare Elimina campioni già presente. Conservati gestori, condizioni di abilitazione e scorciatoie Cmd/Ctrl+I e Cmd/Ctrl+Shift+E. Rimossi i riferimenti ai pulsanti durante caricamento e aggiornamento della selezione.

Compilazione macOS e verifica UI delle tre voci nel menu Modifica e dell’assenza dei pulsanti completate. I gestori e le condizioni del menu sono stati controllati nel sorgente; i dialoghi operativi non sono stati nuovamente collaudati. Nessun dato ESX modificato; suite core e prove multipiattaforma non ripetute per questa modifica dell’interfaccia.

## Menu contestuale dei campioni

L’11 dicembre 2026 aggiunto il menu con tasto destro nell’elenco: Esporta WAV, Elimina campioni, Rinomina campione, Copia campione, Sposta campione, Taglia, Copia, Incolla e Seleziona tutto. Il clic su una riga non selezionata la rende il solo target; su una riga già selezionata conserva il gruppo. Le azioni singole sono disabilitate per selezioni multiple; Seleziona tutto rispetta ricerca e filtro. Taglia/Copia/Incolla usano voci disabilitate, senza reindirizzamento ai campi di testo: la clipboard dei campioni resta da implementare. I dialoghi vengono aperti dopo la chiusura del popup riusando i gestori esistenti.

Compilazione e collaudo UI macOS completati: rinomina del campione 001 con Annulla, selezione 000+001 conservata al clic destro, azioni singole disabilitate e anteprima di eliminazione di due campioni annullata; clic destro sul campione 002 con sostituzione della selezione ed esportazione 002-BD-3.wav annullata; ricerca BD-2 e selezione di tutti e tre i risultati dal popup. Verificato che Taglia/Copia/Incolla restino disabilitati anche su macOS. Nessun dato ESX modificato; suite core e prove nelle VM non ripetute.

## Rimozione del titolo sopra la ricerca

L’11 dicembre 2026 rimossa la label Campioni sopra la ricerca e la relativa riga. Conservati il nome della scheda e il margine superiore dei controlli, recuperando lo spazio del titolo. Verifiche: compilazione macOS e controllo del diff; nessuna modifica al motore ESX, senza ripetere suite core o prove nelle VM.

## Ascolto con clic sulla forma d’onda

L’11 dicembre 2026 collegato il clic sinistro sulla forma d’onda nell’ispettore all’ascolto del campione selezionato dall’inizio. Un secondo clic riavvia l’audio; il pulsante Ascolta/Ferma conserva la funzione di avvio/arresto. Cursore a mano quando è selezionato un solo campione e suggerimento sul clic. Senza selezione il clic non avvia nulla. Riutilizzati player, gestione degli errori, file temporanei e contatore esistenti.

Compilazione e collaudo UI macOS completati: clic senza selezione, avvio di 197 FR1 (8,896 s), avanzamento del contatore e cursore, riavvio al secondo clic (contatore da 0,481 a 0,301 s), arresto tramite Ferma e ritorno a zero; osservato anche il ritorno automatico a riposo al termine. Nessun dato ESX modificato. Suite core e prove nelle VM non ripetute per questa modifica dell’interfaccia; qualità sonora percepita non misurata.

## Play e stop sulla forma d’onda

L’11 dicembre 2026 rimosso il pulsante Ascolta/Ferma dall’ispettore. Il clic sulla forma d’onda usa ora la precedente logica alternata del pulsante: avvia dall’inizio quando è ferma e interrompe azzerando cursore e contatore quando è in riproduzione. Il suggerimento cambia fra ascolto e arresto; il contatore resta sotto la forma d’onda. Le anteprime nel dialogo di sostituzione conservano i propri controlli.

Compilazione macOS e controllo del diff completati; assenza del pulsante verificata nella UI con 197 FR1. Il collaudo automatico dei clic alternati non è stato completato: il controllo grafico ha restituito noWindowsAvailable durante gli input a coordinate, anche dopo aver ricollegato e portato in primo piano la finestra. Logica di alternanza verificata nel sorgente, player e stop già collaudati nella modifica precedente. Nessun dato ESX modificato; suite core e prove nelle VM non ripetute.

Collaudo ripreso e completato l’11 dicembre 2026 sulla stessa build, collegando la copia di test tramite il percorso completo dell’app. Sul campione 197 FR1 (8,896 s), quattro clic consecutivi hanno prodotto play (0,301 s), stop (0,000 s), play dall’inizio (0,511 s), stop (0,000 s). Verificato anche che il clic sulla forma d’onda vuota, senza campione selezionato, non avvii nulla. Nessun errore durante queste prove; copia di test chiusa senza salvataggi. Nessuna modifica al codice richiesta; qualità sonora percepita non misurata.

## Selettori grafici Inizio e Fine

L’11 dicembre 2026 sostituiti i due campi di sola lettura con marker trascinabili sopra l’onda: Inizio verde, Fine ambra, su due righe per mantenerli raggiungibili anche se coincidono. Le posizioni sono espresse in frame, con limiti 0 <= Inizio <= Fine < lunghezza. Trascinamento con cattura del mouse, annullamento su Esc/perdita della cattura e una sola voce nella cronologia al rilascio. Il clic sul corpo dell’onda mantiene play/stop e ascolta il tratto incluso fra i marker; le anteprime di sostituzione e l’esportazione WAV restano complete. Nessun taglio PCM o riduzione della memoria occupata.

Implementati marker ESX mono/stereo, gestione del loop mono fuori intervallo, salvataggio senza ricostruzione dell’audio per le sole modifiche ai marker, Annulla/Ripristina e interazioni con importazione, sostituzione, copia, spostamento ed eliminazione. Suite macOS: 382 controlli superati in sei suite, inclusi 48 nuovi controlli sui marker e anteprima mono/stereo. Collaudo UI: trascinamento di entrambi i marker sul campione 197 FR1, blocco agli incroci, Annulla/Ripristina, play/stop del tratto da 5,097 s, salvataggio su copia e cronologia dopo il salvataggio. La copia ESX-Marker-UI.esx contiene Inizio 83765 e Fine 308533: confronto indipendente di tutti i byte, modificati soltanto i campi dei marker e il valore di loop disattivato, senza alterare audio, pattern, song o dati riservati. File sorgente invariato. Esc/perdita cattura verificati nel sorgente, non simulati nel collaudo UI. Prova fisica ESX-1 rimandata e VM non ripetute come richiesto; qualità sonora percepita non misurata.

## Selettore grafico Inizio loop

L’11 dicembre 2026 spostato Inizio loop dalle proprietà alla forma d’onda, come terzo marker viola su una riga dedicata. Trascinabile nei mono fra Inizio e Fine; su Fine mostra Off, nei campioni stereo è grigio e non modificabile perché manca il relativo campo ESX. L’anteprima durante il trascinamento di Inizio/Fine aggiorna anche la posizione del loop. Commit singolo al rilascio, Annulla/Ripristina, salvataggio e conservazione nelle operazioni audio tramite la cronologia dei marker esistente. L’ascolto resta singolo del tratto Inizio/Fine, senza simulare la ripetizione del loop.

Sei suite e 415 controlli superati, inclusi 33 nuovi test sul loop (81 totali sui marker): limiti, Off, stereo rifiutato, no-op, errori atomici, stato salvato, PCM e anteprima invariati, copie/spostamenti, importazioni e sostituzioni. Collaudo UI macOS dopo riavvio del collegamento grafico: loop di 197 FR1 da Off a 181490, Annulla/Ripristina, trascinamento oltre Fine con ritorno a Off, Annulla e salvataggio ESX-Loop-UI.esx; indicatore stereo disabilitato e tentativo di trascinamento senza effetto. Confronto indipendente della copia: cambiati solo tre byte del campo mono Inizio loop, con Inizio 83765 e Fine 308533 invariati e nessuna modifica a PCM, pattern, song o dati riservati. Le librerie sorgenti restano identiche; collaudo ESX-1 rimandato e VM non ripetute.

## Ascolto in loop e titolo campione editabile

Implementati l’ascolto ripetuto del loop mono fino al secondo clic e la rinomina nel titolo. Il player esegue Inizio/Fine una prima volta, poi ripete Inizio loop/Fine; con Off o stereo termina a Fine. Il cursore usa il tempo effettivo del player e torna al loop senza ripetere l’introduzione. Su macOS AVAudioEngine accoda introduzione e buffer con ripetizione nativa prima dell’avvio; errori ed eccezioni native sono riportati senza chiudere l’app. Il fallback wxSound ripete il tratto nativamente, con un timer per il primo passaggio che può introdurre una pausa; eseguito il controllo sintattico, senza nuove prove nelle VM.

Il titolo è un controllo nativo editabile con slot separato. Campo Nome rimosso dalle proprietà; F2, doppio clic e comandi di rinomina attivano il titolo. Invio/cambio focus confermano, Esc annulla; conferma anche prima del salvataggio. Conservati vincoli del nome e cronologia, con ripristino del nome precedente su input non valido.

Verifiche: sei suite e 429 controlli superati (14 nuovi sulla temporizzazione, 95 totali sui marker); 13 controlli diretti del backend audio macOS su ripetizione oltre la durata, stop, loop da zero, riavvii, offset non valido e ritorno al singolo ascolto. Il test richiede accesso ai componenti audio host: nell’ambiente isolato la loro inizializzazione è rifiutata, ora con errore gestito. UI macOS: loop del campione 197 oltre la prima passata e stop al clic; titolo LOOPUI06, aggiornamento della lista, Annulla/Ripristina, Esc, cambio focus, rifiuto del nome composto solo da spazi, salvataggio con testo ancora in modifica. La copia ESX-Loop-Title-UI.esx conserva il nome e le modifiche ai loop presenti nella sessione; confronto di tutti i byte, PCM, pattern, song e dati riservati invariati. Originali ESX protetti e invariati. Collaudo hardware rimandato, VM non ripetute; qualità sonora percepita non misurata.

## Rimozione dei pulsanti Rinomina, Copia e Sposta

Rimossi dall’ispettore i pulsanti Rinomina campione, Copia campione e Sposta campione, insieme ai riferimenti di abilitazione e disabilitazione. Comandi, scorciatoie, menu Modifica, menu contestuale e titolo editabile conservati. Compilazione macOS e controllo del diff completati; nessuna modifica al motore ESX o audio e nessuna ripetizione delle suite core, dei test audio o delle prove nelle VM per questa rimozione dell’interfaccia.

## Sostituzione nel menu contestuale e parametri modificabili

Rimosso anche il pulsante Sostituisci WAV dall’ispettore e aggiunta l’azione al menu di tasto destro, abilitata soltanto per un campione. Conservati comando nel menu File, scorciatoia Cmd/Ctrl+Shift+I e gestore della sostituzione. Stretch step e Play level sono menu di scelta: Off/1–128 e 0/+12 dB, verificati nel manuale Korg e nelle enumerazioni StretchStep/PlayLevel dell’editor originale. Codifica Stretch: Off = 255, 1–128 = 0–127; Play level = 0/1. Gli altri valori grezzi restano visibili e invariati fino a una scelta esplicita sul relativo parametro.

Modifiche ai soli byte dei parametri, senza riscrivere il PCM, con cronologia e stato salvato. Copie e spostamenti conservano le impostazioni; la sostituzione azzera Stretch e conserva il livello anche se modificato nella sessione. Le scelte si disabilitano senza selezione singola. L’ascolto non simula time-stretch o guadagno Play level: i valori vengono salvati nell’ESX.

Verifiche: compilazione macOS, sei suite e 477 controlli superati, inclusi 48 nuovi test sui parametri (143 totali sui marker/parametri), codifica di tutte le 129 scelte Stretch, mono/stereo, valori sconosciuti, errori atomici, salvataggi e cronologia mista con tutte le operazioni audio. Verificatore indipendente sul file reale: copia ESX-Parameters-Verified.esx con Stretch 16 e Play level +12 dB, rilettura riuscita e soltanto due byte modificati (1769762 e 1769764); PCM, marker, pattern, song e dati riservati identici. Originale invariato. Collaudo UI non completato: il collegamento CUA alla copia di test è scaduto con unknown or expired node_repl continuation; nessun esito interattivo viene dichiarato. Test audio nativi precedenti conservati, backend non modificato; hardware rimandato e VM non ripetute.

## Play level nell’ascolto

Applicato Play level all’ascolto del tratto Inizio/Fine, al loop e a entrambi i WAV nel confronto di sostituzione. Per rispettare il margine descritto nel manuale Korg, 0 dB attenua di 12 dB il solo PCM temporaneo; +12 dB riproduce il livello originale del WAV senza introdurre clipping. I valori sconosciuti conservano i byte originali e usano il margine di 0 dB nell’ascolto. Cambiare livello ferma la riproduzione e il clic successivo applica la scelta. PCM ESX, esportazione WAV, memoria e punti di loop restano invariati; Stretch non viene simulato.

Compilazione macOS e sei suite superate: 495 controlli, inclusi 18 nuovi sull’anteprima (161 totali sui marker/parametri), con verifica di mono/stereo, estremi PCM, intervallo, loop, valori sconosciuti, cronologia e stato salvato. Confronto indipendente di tutti gli 8488 frame di 000 BD-1 dal file reale: 0 dB corrisponde all’attenuazione di riferimento, +12 dB è identico byte per byte al WAV esportato, differenza RMS 11,999996 dB. Originale, esportazione e stato del documento invariati; tornando a 0 dB si recupera l’ESX originale. Collaudo interattivo di questa modifica non ripetuto; nessun nuovo esito UI dichiarato. Backend audio nativo invariato e 13 test precedenti conservati senza ripetizione. Collaudo hardware rimandato; VM non ripetute come richiesto.

## Zoom e navigazione della forma d’onda

Implementati nell’ispettore zoom sul puntatore con Cmd/Ctrl+rotella, controlli −/+, barra di scorrimento nativa e trascinamento del corpo dell’onda. «Tutto», Home e 0 ripristinano il campione completo; Pagina su/giù scorrono la vista. Picchi esatti del tratto visibile tramite cache multirisoluzione e, agli ingrandimenti maggiori, singoli frame PCM con punti e linee. Tempi della vista aggiornati e lunghezza/durata della selezione separate dallo zoom. Click dell’onda e Spazio conservano il comando ascolta/ferma; trascinamento, perdita della cattura ed Esc non lo attivano.

Marker selezionabile con clic o su/giù, bordo bianco, spostamento di un frame con sinistra/destra e dieci con Maiusc. Vincoli, loop Off e indisponibilità del loop stereo conservati. Marker fuori vista indicati ai bordi e raggiungibili cliccando l’etichetta, senza modificarli. Trascinamento in coordinate della vista ingrandita con un solo commit al rilascio, senza arrotondare i marker su un clic fermo. Lo zoom si conserva dopo modifiche e Annulla/Ripristina sullo stesso campione; si reimposta cambiando campione. Navigazione separata da PCM, marker, stato modificato e riproduzione, senza riavviare l’audio o cambiare intervallo e loop.

Compilazione macOS completata e 540 controlli superati in sette suite, inclusi 45 nuovi su viewport, limiti, sequenze di gesti, canali e picchi confrontati con scansioni indipendenti. Aggiunto un test nativo facoltativo del componente wxWidgets (`ESX_BUILD_GUI_TESTS=ON`), eseguito in una finestra propria sulla fixture factory usata soltanto in lettura: 40 verifiche con eventi wx sintetici su wheel, scrollbar, pan, click, Esc, cattura persa, tastiera, trascinamento ingrandito con Annulla, stereo, vuoto, singolo frame e larghezza 320. Verificati PCM esportato, anteprima, offset loop e stato ESX invariati durante la navigazione. Non è un collaudo manuale con mouse reale e non misura la qualità sonora; backend audio invariato e 13 test audio precedenti non ripetuti. SHA256 della fixture originale invariato; hardware rimandato e VM non ripetute.


## Pattern 0.7: elenco, ispettore e assegnazioni

Implementate le fasi 1 e 2: ricerca nome/slot e filtro per banco A–D, titolo editabile, BPM 20,0–300,0 con un decimale e lunghezza in lettura. Tabella delle 14 parti con campione: slot, nome, riferimenti mancanti o sconosciuti e stato stereo; selettore dei campioni compatibili e Off. Ascolto/stop del campione con marker, loop e Play level e collegamento allo slot nella scheda Campioni, rimuovendo i filtri. L’ascolto non simula i parametri della parte o il sequencer. Vincoli Stretch/Slice e stato delle coppie stereo rappresentati senza cancellare assegnazioni esistenti. Audio In/Accent non assegnabili; lunghezza, sequenze e altri parametri restano in lettura.

Cronologia unica per modifiche a pattern e campioni, con metadati preservati durante importazione, sostituzione, eliminazione e rimappatura dei campioni spostati. Nome e BPM vengono confermati anche prima di salvataggio, cambio scheda e chiusura. Salva copia mantiene la cronologia e protegge il file caricato. Nessun autosalvataggio dei dati musicali. Modifiche puntuali ai byte del nome, ai bit del tempo e ai puntatori delle parti; tutti gli altri dati sono conservati.

Compilazione macOS e 606 controlli superati in otto suite: 66 nuovi sul motore, incluso il round-trip di tutti i 2801 tempi ammessi, limiti/errori atomici, valori esistenti, parti stereo/Stretch/Slice, riferimenti inversi, cronologia mista e punti salvati. Pannello verificato su macOS con 38 controlli ed eventi wx sintetici in una finestra propria, compresi ricerca/banchi, selezione durante una modifica pendente, validazione, assegnazioni, richieste di ascolto/stop e apertura del campione, vuoti/stereo, layout 760×520, salvataggio e riapertura. Il test audio del pannello verifica le chiamate, senza misurare la qualità sonora; backend audio invariato e test nativi audio precedenti non ripetuti.

Confronto indipendente della copia ESX-Pattern-UI.esx con la fixture factory: B.02 rinominato PATUI07, tempo 128,7 BPM, Drum 1 assegnato a 001. Soltanto dieci byte differenti, tutti nei tre campi previsti; PCM e metadati dei campioni, altri pattern, step, effetti, motion sequence, Song, globali e dati riservati identici. SHA256 copia b1ec8931c063b88abed6f234e591978cca86ed9744aa2f2934896725bf959867. Originale invariato. Preview 0.7 separata dalla 0.6; hardware rimandato e VM non ripetute come richiesto.

Il completamento dell’ascolto singolo ripristina il pulsante e libera player/file temporaneo; il controllo usa anche la durata del tratto per wxSound, che non segnala autonomamente la fine. La ripetizione del loop non viene interrotta da questo limite. Verificato nel test del pannello il completamento con pulizia, seguito da riavvio e stop al secondo clic.

## Clipboard e gestione Pattern/Parti

Implementati nel motore (`src/pattern_transfer.cpp`, `src/esx.cpp`) e nell’interfaccia (`src/pattern_panel.hpp`, `src/app.cpp`):

- **Clipboard Pattern e Init**: copia, taglio (copia + ripristino Init) e incolla dell’intero blocco da 4280 byte con aggiornamento di nome, BPM, lunghezza (`bars`), assegnazioni dei campioni, riferimenti inversi `sample.patterns`, sequenze, effetti e motion sequence; ripristino Init con conferma se usato in Song attive.
- **Trasferimenti Pattern e riferimenti Song**: anteprima e esecuzione di Copia, Sposta (con ripristino Init dell’origine) e Scambia tra i 256 slot, rilevando le Song attive (`patternSongReferences`) ed evitando di alterare le Song Init inutilizzate; aggiornamento atomico e singolo pass delle posizioni Song senza doppio scambio, con consenso esplicito per sovrascritture non-Init o slot referenziati.
- **Clipboard e gestione Parti**: copia, taglio, incolla tra parti della stessa famiglia (`Drum`, `Keyboard`, `Stretch`, `Slice`, anche tra pattern diversi), scambio tra parti compatibili nello stesso pattern e inizializzazione singola; rifiuti atomici per famiglie incompatibili.
- **Interfaccia**: menu dedicato `Pattern`, menu contestuali con tasto destro su elenco pattern e tabella parti (incluso sottomenu di scambio parte), e collegamento di `Modifica → Taglia/Copia/Incolla` al widget con focus senza interferire con la modifica del testo nei campi ricerca/nome/BPM.

Verifiche macOS dopo l’ultima modifica: compilazione core e GUI Release con wxWidgets 3.3.4 statico; **656 controlli in otto suite CTest** (inclusi 116 controlli in `esx_pattern`, +50 sui nuovi casi), **50 controlli nativi** con eventi wx sintetici in `esx-pattern-panel-tests` e **40 controlli nativi** in `esx-wave-view-tests` sulla fixture `ESX-Factory-Data.esx` in lettura. Verifica binaria indipendente su copia di `ESX-Factory-Data.esx` dopo spostamento `C.01 → D.64` con aggiornamento Song: riconosciuti 104 slot Init (`C.25–D.64`), aggiornate soltanto origine, destinazione e le 5 posizioni di `C.01` nella Song 1 (`PartyOn!`), zero differenze fuori dalle aree attese e fixture originale invariata. Collaudo interattivo manuale dei nuovi dialoghi/menu popup con mouse reale, collaudo audio/VM e prova hardware ESX-1 restano da fare.
## Operazioni multiple, scambio e appunti dei campioni

Motore (`src/sample_transfer.cpp`): `planSampleTransfer`, `previewSampleBatch`/`transferSamples` con modalità Copia, Sposta e Scambia, `copySample`, `planPaste`, `previewPaste`/`pasteSamples`. Tutte le operazioni passano da un’unica disposizione atomica: snapshot completi (intestazione, slice, blocchi audio) collocati negli slot di destinazione, slot liberati e rimappatura simultanea delle assegnazioni, così uno spostamento ciclico coincide con uno scambio. Validazione completa tramite rilettura prima di registrare un solo passo di cronologia. Corretto `applyEdit`, che trattava come semplice rinomina qualsiasi modifica con nome prima/dopo e senza audio importato: ora la scorciatoia vale solo senza copie e senza cambi di rimozione, necessario per sovrascrivere uno slot occupato nello scambio.

Interfaccia (`src/app.cpp`): dialogo Copia/Sposta unico per uno o più campioni, con primo slot libero, tabella origine → destinazione, memoria, pattern coinvolti e consenso per destinazioni già assegnate; dialogo «Scambia campione con…»; Taglia/Copia/Incolla dei campioni nel menu Modifica (con focus sull’elenco) e nel menu contestuale. Stretch step 128–254 mostrato come «Off (valore originale N)».

Verifiche: nuova suite `esx_sample_batch` (64 controlli): copia e spostamento multipli identici byte per byte alle operazioni singole in sequenza, spostamento ciclico identico allo scambio, scambio mono/stereo con audio/metadati/slice/riferimenti, composizione con rinomina e sostituzione, appunti nella stessa libreria (identici alla copia) e in un’altra, rifiuti atomici, capacità. 9 suite CTest superate, 720 controlli in totale. Verifica indipendente in Python su `ESX-Factory-Data.esx` dopo scambio 000↔001, spostamento 002/003 → 198/199 e incolla di 004 in 200: tutti i 384 slot corrispondono alla mappatura attesa, 733 assegnazioni rimappate senza discrepanze, fuori da campioni e assegnazioni cambiano solo contatore mono e fine dell’area audio. Collaudo interattivo macOS con mouse e tastiera reali su copia della fixture: selezione multipla, copia di 3 campioni in 198–200, Annulla, scambio dal menu contestuale (688 assegnazioni in 145 pattern, confermate sul file), Copia/Incolla, Stretch 128 su FR0. Non collaudati in UI: Taglia, incolla fra due librerie, salvataggio dal pannello; hardware rimandato.

## Lunghezza e parametri del pattern

Mappa dell’intestazione del pattern ricavata da `PatternImpl.java` dell’editor skratchdot e confermata sul manuale Korg (pagine 41–45 e 62–63) e sulla distribuzione dei valori nei 256 pattern factory: byte 10 Swing (0–25 = 50–75%), byte 11 Lunghezza (bit 0–2), bit riservato 3, Beat (bit 4–5), Roll type (bit 6–7), byte 12 Catena FX, byte 13 Last step (0–15), byte 14 Scala arpeggiatore (bit 0–4, bit 5–7 riservati e non nulli in 98 pattern factory), byte 15 Nota centrale. I byte 16–23 sono maschere per parte (mute, swing, uscita, accent), rese modificabili nella sezione successiva.

Motore: `setPatternParameter`/`patternParameter` modificano soltanto i bit del campo, con cronologia comune e stato salvato. Lunghezza e Last step non toccano i dati degli step, come sulla ESX-1 (manuale p. 63: i dati oltre Last step sono mascherati e tornano attivi). Il cambio di Beat fra pari e terzine riporta Last step a 16/12 nello stesso passo, mentre 16↔32 e 8Tri↔16Tri lo conservano. Valori grezzi fuori intervallo (per esempio Roll type 3) decodificati senza normalizzarli. Ordine di m3rd/M3rd (26/27) preso da skratchdot: nel manuale le due righe hanno numerazione invertita.

Interfaccia: otto menu di scelta nell’ispettore Pattern al posto dell’etichetta «N battute», con suggerimenti, voce «Valore esistente (N)» per i valori sconosciuti e aggiornamento della colonna Battute.

Verifiche: 62 nuovi controlli in `esx_pattern` (178 in totale): decodifica, bit isolati per ogni parametro, Annulla/Ripristina, rilettura, regole del Beat, conservazione dei dati degli step, rifiuti atomici, appunti dei pattern e cronologia mista. 9 suite CTest, 782 controlli. Verifica indipendente sulla fixture factory dopo otto modifiche su A.01–A.07: soltanto 8 byte diversi, tutti nei campi attesi, bit riservati conservati. Collaudo interattivo macOS con mouse reale: Lunghezza 8 → 4 su A.01 con aggiornamento dell’elenco, Beat 16 → 8Tri con Last step a 12, un solo Annulla che ripristina entrambi. Non collaudati in UI: salvataggio dal pannello; hardware rimandato.

## Maschere per parte del pattern

Mappa confermata dalla [MIDI Implementation ufficiale Korg](https://github.com/juvation/esx/blob/master/doc/ESX1midiimp.txt) (TABLE5 e TABLE22), che conferma anche la mappa dei byte 10–15 usata per i parametri: byte 16–17 Mute/Solo, 18–19 Swing, 20–21 uscita (1 = L/R, 0 = 3/4), 22–23 Accent, ciascuno a 16 bit big-endian con bit 0–8 Drum 1–7B, 9–10 Keyboard 1–2, 11–12 Stretch 1–2, 13 Slice, 14 Audio In. Nella maschera mute il bit 15 indica la modalità Solo, in cui i bit valgono 0 = solo attivo. I pattern factory confermano l’ordine (per esempio Demo3-1 mute 0x00ff = Drum 1–7B, A.02 House2 mute 0x0010 = Drum 5); nessun pattern factory è in modalità Solo. La tabella delle scale dell’arpeggiatore non è nella MIDI Implementation: l’ordine di m3rd/M3rd resta da confermare.

Motore: `Pattern::partStatus`, `patternPartFlag`, `patternSoloMode`, `patternPartSoloed`, `setPatternPartFlag`. Ogni modifica cambia un solo bit e conserva il bit 15, nella cronologia comune. In modalità Solo il mute non è modificabile: il motore rifiuta la modifica con un messaggio, senza toccare il file.

Interfaccia: tabella «Stato delle parti» nell’ispettore Pattern con 15 righe e quattro colonne di caselle (Mute, Swing, Acc., L/R), suggerimento con il significato di ogni colonna, messaggio di attività per ogni modifica e nota per i pattern in modalità Solo. Colonne ridotte per stare nella larghezza dell’ispettore su macOS, dove la tabella nativa aggiunge margine a ogni colonna.

Verifiche: 47 nuovi controlli in `esx_pattern` (225 in totale): decodifica sulla fixture, ordine dei bit, un byte per modifica e per ogni maschera, Annulla/Ripristina, rilettura, no-op, modalità Solo, rifiuti, appunti dei pattern e cronologia mista. 9 suite CTest, 829 controlli. 5 nuovi controlli nativi del pannello (55 in totale): valori di A.02, casella Accent che cambia un solo byte, Annulla, larghezza a 760×520. Collaudo interattivo macOS con mouse reale su copia della fixture: valori di A.02 corretti, mute su Keyboard 2 con indicatore di modifica e Annulla dal menu, Accent su Drum 1 salvato con Salva copia ESX. Il confronto byte per byte della copia mostra un solo byte cambiato (pattern A.02, offset 23: 0xec → 0xed); file di partenza e originale invariati. Non collaudati: un pattern in modalità Solo nella UI (non ce ne sono fra i factory) e l’effetto sullo strumento; hardware rimandato.

## Griglia degli step

Formato dalla TABLE23 della MIDI Implementation Korg: per Drum (byte 18–33 della parte), Stretch/Slice (16–31), Audio In (12–27) e Accent (2–17) ogni riga è una bitmap di 16 byte con 128 step, byte 0 bit 0 = step 1. Gli step sono disposti in 8 battute da 16: nei pattern factory in terzine (HipHop2, FJazz8) gli step usati sono 1–12 di ogni battuta, e i dati oltre Lunghezza o Last step restano nel file. Le Keyboard hanno invece una nota per step (byte 18–145, bit alto = nessuna nota; gli step vuoti dei factory conservano la nota, per esempio 0xbc) e un gate per step (146–273).

Motore: `patternSteps`, `setPatternSteps` (una riga intera, un passo di cronologia, registrati soltanto i byte cambiati), `setPatternStep`, `patternStepRowName`, `patternStepRowEditable`. Le righe Keyboard sono in sola lettura e la modifica è rifiutata senza toccare il file.

Interfaccia: nuovo controllo `StepGrid` (`src/step_grid.hpp`) sotto l’elenco dei pattern, in un divisore trascinabile. Clic per cambiare uno step, trascinamento lungo una riga applicato al rilascio come un solo passo di Annulla, tastiera (frecce, Spazio/Invio, Pagina su/giù, Home/Fine), menu contestuale per svuotare la battuta o la parte e ripetere la battuta in tutte le battute. Battute oltre la Lunghezza e step oltre il Last step attenuati e non modificabili; gruppi di 4 step (3 in terzine); Accent in arancione; Keyboard in corsivo; parti in mute indicate con «(M)». Su macOS lo sfondo è trasparente e i colori sono traslucidi, perché il colore della scheda nativa non è noto a wxWidgets; sulle altre piattaforme i colori sono miscelati sullo sfondo opaco.

Verifiche: 60 nuovi controlli in `esx_pattern` (285 in totale): ordine dei bit, offset di tutte le righe, righe Keyboard, un bit per modifica, Annulla/Ripristina, rilettura, no-op, righe intere, dati mascherati conservati, rifiuti, appunti di pattern e parti, cronologia mista. 9 suite CTest, 889 controlli. 10 nuovi controlli nativi del pannello (65 in totale): clic, trascinamento come un solo passo di Annulla, Keyboard in sola lettura, battuta 2, pagina conservata dopo l’aggiornamento, step mascherati, larghezza a 760×520. Collaudo interattivo macOS con mouse e tastiera reali su copia della fixture (A.01 House1): clic su Drum 2 step 1, trascinamento su Drum 3 step 2–6 annullato e ripristinato in un solo passo dal menu, frecce e Spazio per spegnere Drum 4 step 8, Pagina giù, menu contestuale «Ripeti la battuta 1 di Drum 2 in tutte le battute», finestra a 760×520. La copia salvata differisce dalla fixture per 15 byte, esattamente quelli attesi nelle tre righe; il file di partenza è invariato. Non collaudati: Windows/Linux (sfondo opaco) e l’effetto sullo strumento; hardware rimandato.

## Campioni delle parti nelle righe

Su richiesta dell’utente, il menu del campione e i pulsanti di ascolto e apertura sono stati integrati nell’elenco delle parti, al posto della tabella Parte/Slot/Campione/Stato e dei controlli separati sotto di essa. La tabella nativa macOS non può contenere un menu diverso per ogni riga (Stretch e Slice accettano solo alcuni campioni), quindi ogni parte è una riga con controlli nativi: nome, menu del campione, ▶/■ e ↗. Gli avvisi compaiono sotto la riga solo quando servono; il menu riporta il dettaglio nel suggerimento. La riga selezionata (clic, frecce su/giù, focus sui suoi controlli) resta la destinazione di appunti, scambio e inizializzazione della parte e del menu contestuale. I menu vengono ricostruiti solo quando cambiano le loro voci: il cambio di pattern nel test nativo scende da circa 334 ms a 118 ms per selezione rispetto a 0.7 (stessa macchina, inclusa la nuova griglia degli step).

Verifiche: 67 controlli nativi del pannello (2 nuovi sul passaggio dell’ascolto fra righe; gli altri adattati alle righe). Collaudo interattivo macOS con mouse reale su copie della fixture: selezione e ascolto da ▶, cambio del campione di Drum 3 dal menu della riga e Annulla, avviso «Riferimento non riconosciuto» con ▶/↗ disattivati su una copia con riferimento 500 su Drum 1, finestra a 760×520. Non collaudati: Windows/Linux, avviso stereo nella UI (nessun campione stereo nella fixture; coperto dal test nativo).

## Parti nel sequencer

Su richiesta dell’utente, «Campioni delle parti» e «Stato delle parti» sono stati spostati dall’ispettore nel sequencer: ogni riga riunisce nome, menu del campione, ▶/↗ (controlli nativi a sinistra), le caselle di stato M/Sw/Acc/Out e gli step (disegnati da `StepGrid`). La griglia non scorre più da sola: righe native e griglia stanno nello stesso contenitore scorrevole e condividono l’altezza di riga, calcolata dai controlli nativi. Gli avvisi sotto la riga sono diventati un simbolo ⚠ con suggerimento, per mantenere l’altezza fissa. Nei pattern in modalità Solo la colonna M diventa «Solo», non modificabile, e una nota sopra il sequencer elenca le parti in solo. I controlli delle righe usano la variante compatta di macOS e il divisore viene posizionato all’apertura in base all’altezza reale del sequencer, così le 16 righe sono visibili in una finestra di 1380×836; l’ispettore contiene ora titolo, BPM e parametri (larghezza minima 290). A 760×520 il sequencer scorre anche in orizzontale per raggiungere gli step.

Verifiche: 67 controlli nativi del pannello, con i controlli di stato riscritti sulla griglia (Accent su Drum 1, uscita 3/4 su Drum 5, Swing su Audio In: un solo byte ciascuno; riga Accent senza stato; parte selezionata dal clic). 9 suite CTest superate. Collaudo interattivo macOS con mouse reale su copia della fixture: 16 righe visibili a 1380×836, casella Acc di Drum 1 attivata e annullata dal menu, finestra a 760×520 con scorrimento orizzontale. Non collaudati: Windows/Linux, modalità Solo nella UI (nessun pattern factory in Solo; coperta dai test del motore).

## Editor delle note Keyboard

Motore: `patternStep` legge stato, nota e gate di uno step; `editPatternSteps` applica più modifiche (stato, nota, gate) in un solo passo di Annulla tramite `commitPatternBytes`, che registra solo i byte cambiati anche se non contigui. Le righe Keyboard diventano modificabili anche dalla griglia: accendere o spegnere uno step cambia solo l’MSB del byte della nota, così l’altezza resta conservata come sulla ESX-1 (nei dati factory gli step spenti valgono per lo più 0xbc = C4 spento). Gate secondo la tabella *T7-1 della MIDI Implementation Korg (0,25–32 a quarti, 32,5–64 a mezzi, 65–128 a step interi); unità in step confermata dal manuale ESX-1 (1,0 = uno step, legato se raggiunge la nota successiva).

Interfaccia: nomi delle note nelle celle Keyboard, barre del gate per Keyboard e Audio In (anche dalla battuta precedente), primo clic su uno step attivo = selezione e secondo clic = spegnimento, «Nota» e «Gate» accanto al titolo «Sequencer» (si dispongono su una seconda riga nelle finestre strette), Alt+↑/↓ semitono, Alt+Maiusc+↑/↓ ottava, Alt+←/→ gate, trasposizione di battuta o parte e ripetizione della battuta con note e gate dal menu contestuale.

Verifiche: 451 controlli del motore Pattern (166 nuovi: tabella dei gate, nomi delle note, MSB, scritture di riga che conservano le altezze, modifiche multiple atomiche, rifiuti, Audio In, appunti delle parti); 85 controlli nativi del pannello (byte esatti per accensione, nota, gate, Alt+frecce, Audio In, step mascherati, primo/secondo clic). 9 suite CTest superate. Collaudo interattivo macOS con mouse e tastiera reali su copia della fixture: selezione di A#1 su Keyboard 1 di A.01, Option+↑ e Option+Maiusc+↑ fino a B2, Option+→ gate 3,25 → 3,50, «Trasponi la battuta 1 → +1 semitono» dal menu contestuale, quattro Annulla dal menu con ritorno allo stato iniziale, finestra a 760×520. Non verificati: ascolto delle note (l’ascolto non simula il sequencer), Windows/Linux, strumento.

## Parametri delle parti e divisore

Motore: `PartParameter` con 21 parametri e mappa per famiglia secondo le tabelle TABLE6 (Drum), TABLE7 (Keyboard), TABLE8 (Stretch/Slice), TABLE9 (Audio In) e TABLE10 (Accent) della MIDI Implementation Korg; la mappa è stata confrontata con i 256 pattern factory: tutti i valori sono negli intervalli previsti (tipo filtro 0–3, forma 0–4, effetto 0–2, motion 0–2, destinazioni Audio In solo 1–3). I dati factory hanno bit riservati non nulli (bit 6–7 dei flag, bit 3 del byte di modulazione, byte 3 a 0xff) e il bit 5 dei flag Audio In, che la tabella non assegna a Reverse, è attivo in 55 pattern: le scritture toccano solo i bit del parametro. Slice No. aggiunto in seguito (vedi «Numero di slice»).

Interfaccia: sezione «Parte» nell’ispettore per la riga selezionata (righe dei campioni, Audio In e Accent), con cursori, menu e caselle; parametri assenti nascosti; valori fuori intervallo mostrati come «Valore esistente» e conservati. I cursori scrivono al rilascio, o dopo 0,4 s senza movimento a pulsante rilasciato, e prima di Annulla, salvataggio o cambio di pattern.

Divisore: wxSplitterWindow invia `SASH_POS_CHANGED` anche durante i ridimensionamenti, e questo sovrascriveva l’altezza preferita. Ora l’altezza preferita del sequencer cambia solo con un trascinamento (`SASH_POS_CHANGING`) e viene applicata con `SASH_POS_RESIZE`; l’elenco dei pattern conserva almeno 100 punti.

Verifiche: 3261 controlli del motore Pattern (ogni parametro di ogni riga contro una tabella degli offset scritta separatamente: presenza, lettura, scrittura dei soli bit, bit riservati, rilettura, Annulla/Ripristina, intervalli, Accent Off/TrigHold, appunti delle parti); 102 controlli nativi del pannello (cursore che non scrive durante il trascinamento e scrive un solo byte al rilascio, valore in sospeso scritto da `commit()`, menu, casella Reverse su un solo bit, Keyboard/Audio In/Accent, altezza del sequencer ripristinata dopo 760×520). 9 suite CTest superate. Collaudo interattivo macOS con mouse reale su copia della fixture: trascinamento del Livello di Drum 1 da 73 a 29, un Annulla riporta 73 e un Ripristina 29; finestra a 760×520 e ritorno a 1380×836 con tutte le 16 righe; clic su «Audio In» con i soli parametri previsti. Non verificati: effetto sonoro dei parametri (l’ascolto non li simula), Windows/Linux, strumento.

## Effetti del pattern

Motore: `EffectParameter` (tipo, Edit 1, Edit 2, motion) sui 4 byte di ciascun effetto (TABLE11, byte 1148, 1152, 1156 del pattern); nomi dei 16 tipi e dei loro Edit dalla TABLE24; valori con segno per i guadagni EQ e l’Offset del Talking Mod. Nei 256 pattern factory i tipi sono 0–15, gli Edit 0–127 e la motion 0/1, senza bit fuori intervallo. Le 14 divisioni dei delay BPM Sync (*T24-1) non hanno soglie documentate: sono ricavate con la stessa divisione in parti uguali che le tabelle *T1-3, *T1-6 e *T1-9 usano (per esempio 0x00–0x2A, 0x2B–0x55, 0x56–0x7F per tre valori); da verificare sullo strumento. Il campo Sensitivity del Compressor è documentato come −2400~+2400 ma memorizzato come 0–127: è mostrato il valore memorizzato.

Interfaccia: sezione «Effetti» nell’ispettore fra i parametri del pattern e quelli della parte; i cursori usano lo stesso meccanismo dei parametri delle parti (un trascinamento = un passo di Annulla).

Verifiche: 3300 controlli del motore Pattern (39 nuovi: offset, nomi, valori mostrati, scrittura di un solo byte, Annulla/Ripristina, rifiuti, appunti dei pattern); 111 controlli nativi del pannello (tipo, cursore che scrive solo al rilascio, interruttore della motion, valore in sospeso scritto da `commit()`). 9 suite CTest superate. Collaudo interattivo macOS con mouse e tastiera reali su copia della fixture: FX2 di A.01 da Reverb a BPM Sync Delay con etichette aggiornate (Time 1/6, Depth), Annulla dal menu con ritorno a Reverb, Time 63, Level 89. Non verificati: effetto sonoro, soglie delle divisioni BPM Sync sullo strumento, Windows/Linux.

## Motion sequence (prima fase)

Formato (TABLE12/TABLE25 della MIDI Implementation Korg): 24 registrazioni da 130 byte a partire dal byte 1160 del pattern; 2 byte di numero di operazione (parte × 0x20 + parametro, 0x1e0 Accent Level, 0x1e4 + 4 × effetto + 1/2 per gli Edit, 0xffff = vuota) e 128 valori nella scala 0–127 dei controlli MIDI, con MSB = nessun valore. Confronto con i 256 pattern factory: 106 pattern usano la motion, le registrazioni sono sempre all’inizio e ordinate per numero di operazione, una parte può averne più d’una (43 pattern), tutti i numeri usati sono registrabili secondo la tabella, le parti con registrazioni hanno sempre la Motion attiva (Smooth o TrigHold). Gli step senza valore conservano spesso l’ultimo valore nei 7 bit bassi (per esempio 0xc0): la cancellazione imposta solo l’MSB.

Interfaccia: corsia sotto Accent nella griglia, allineata agli step, con barre per i valori, linea del centro (64), step mascherati attenuati e avviso se la Motion della parte o dell’effetto è disattivata; menu della registrazione mostrata nella colonna delle parti; selezione automatica della registrazione della parte scelta.

Verifiche: 3837 controlli del motore Pattern (537 nuovi: riconoscimento dei 512 numeri di operazione confrontato con i 289 della tabella Korg, nomi, testi dei valori con le soglie *T1-2/3/4/5/7, lettura, scrittura dei soli byte dei valori, cancellazione con i bit bassi conservati, Annulla/Ripristina, rifiuti, appunti dei pattern); 125 controlli nativi del pannello (disegno di una rampa su 4 step in un solo passo di Annulla, cancellazione con Alt, tastiera, cambio registrazione, cambio pattern, parte con registrazione, pattern senza motion). 9 suite CTest superate. Collaudo interattivo macOS con mouse reale su copia della fixture: rampa disegnata sugli step 6–10 di «Drum 2 · Level» in A.01 e Annulla dal menu con ritorno ai valori originali. Non verificati: riproduzione della motion (nessun motore audio di pattern), Windows/Linux, strumento.

## Motion sequence (seconda fase)

Motore: `patternMotionOperations` elenca i 289 numeri di operazione registrabili; `addPatternMotion` rifiuta numeri non registrabili, doppioni e la 25ª registrazione, inserisce la nuova registrazione senza valori (128 × 0x80) mantenendo l’ordine per numero di operazione come nei dati factory, riscrive i 24 slot (vuoti = 0xffff + 0x80) e, se necessario, attiva la Motion della parte (Smooth, TrigHold per Accent) o dell’effetto nello stesso passo di Annulla; `removePatternMotion` compatta gli slot successivi e lascia invariati gli interruttori Motion.

Interfaccia: pulsanti «+» e «−» accanto al menu della corsia. Il menu di «+» propone i parametri della parte selezionata, poi i sottomenu «Altre parti» ed «Effetti» (Edit con i nomi del tipo scelto); i parametri già registrati sono disattivati. «+» è disattivato con 24 registrazioni, «−» senza registrazioni.

Verifiche: 3866 controlli del motore Pattern (29 nuovi: inserimento ordinato, attivazione della Motion, rifiuti, limite di 24, eliminazione con compattazione, Annulla/Ripristina); 133 controlli nativi del pannello (aggiunta di un parametro di parte e di un Edit di effetto, rifiuto del doppione, disegno sulla nuova registrazione, eliminazione, Annulla). 9 suite CTest superate. Collaudo interattivo macOS con mouse reale su copia della fixture: in A.04 aggiunta di «Drum 1 · Pitch» dal menu «+» (corsia vuota, Motion di Drum 1 da Off a Smooth), rampa disegnata su 7 step, eliminazione con «−» (selettore tornato a «Drum 4 · Cutoff», Motion di Drum 1 rimasta Smooth), tre Annulla dal menu fino allo stato iniziale con Motion Off. File su disco invariato. Non verificati: riproduzione sulla ESX-1 delle registrazioni create, Windows/Linux.

## Numero di slice

Formato: byte 2 dei parametri Drum (TABLE6) e Keyboard (TABLE7), MSB = All, altrimenti la slice a partire da 0. Il manuale ESX-1 (Pattern mode, «Slice No.») indica All oppure 1–128, numerate come i tasti degli step: l’interfaccia mostra quindi slice + 1. Il numero di slice di un campione mono è il byte 37 dell’intestazione: nei 200 campioni factory coincide sempre con le voci usate della tabella delle slice (16 byte per slice a 0x1b4200 + 2048 × campione; massimo factory 43). Nei 256 pattern factory i valori sono 0 (1628 parti, quasi tutte senza campione Slice), 0x80 o 0xff per All, e slice inferiori al numero di slice del campione assegnato salvo 5 parti con valore 1 su campioni senza slice, conservate come lette.

Motore: `Sample::slices`, `patternPartHasSlice`, `patternPartSlice`, `patternPartSliceCount`, `setPatternPartSlice`; rifiuta Stretch/Slice/Audio In/Accent, parti senza campione Slice (come lo strumento) e slice inesistenti; All imposta solo l’MSB. Interfaccia: voce «Slice» in cima alla sezione «Suono» dei parametri della parte, disattivata senza campione Slice; valori fuori dal campione mostrati come «N (non nel campione)» e conservati.

Verifiche: 3889 controlli del motore Pattern (23 nuovi: lettura, conteggio, scrittura di un solo byte, MSB per All, Annulla/Ripristina, rifiuti atomici, assegnazione di un campione Slice, appunti delle parti); 140 controlli nativi del pannello (A.03 Drum 5 con GtrLP-1: 14 slice, slice 10, All, slice 1, Annulla, parti senza slice). Collaudo interattivo macOS con mouse reale su copia della fixture: A.03 Drum 5 da 10 ad All dal menu e Annulla dal menu. Non verificato sullo strumento che la numerazione corrisponda al display.

## Editor delle Song

Formato (TABLE15–TABLE21 della MIDI Implementation Korg e mappa del file): 64 song da 528 byte a 0x130000 con nome, tempo (stessa codifica dei pattern), Tempo lock, lunghezza − 1, Mute hold, song successiva (0 = Off), numero di eventi, 256 numeri di pattern e 256 trasposizioni con segno; eventi da 8 byte a 0x138400, al massimo 20000 per tutte le song. Nel file factory i 1380 eventi delle song 01–04 sono consecutivi nell’ordine delle song, ordinati per posizione, battuta e step, tutti su posizioni esistenti; dopo l’ultimo evento l’area è a zero, e le posizioni oltre la lunghezza sono a zero. Non esiste un contatore globale degli eventi nel file (verificato cercando il totale nelle aree di intestazione e riservate).

Motore: `rebuildSongs`, `renameSong`, `setSongTempo`, `setSongParameter`, `setSongPosition`, `insertSongPosition`, `removeSongPosition`, `moveSongPosition`, `songPositionEvents`, `songEventProblem`, su byte assoluti nella cronologia comune (`commitRawBytes`). Inserimento, eliminazione e spostamento riscrivono le posizioni della song e i suoi eventi: gli eventi seguono le posizioni (spostando una posizione i suoi eventi si spostano in blocco e restano ordinati), quelli della posizione eliminata vengono rimossi, gli eventi delle song successive compattati e la coda liberata azzerata. Rifiutati: più di 256 o meno di 1 posizione, valori fuori intervallo, modifiche strutturali di song con eventi se l’area eventi non è riconosciuta.

Interfaccia: nuovo `SongPanel` al posto della panoramica in sola lettura; conferma prima di eliminare una posizione con eventi; Canc e Alt+↑/↓ sull’elenco delle posizioni.

Verifiche: 3938 controlli del motore Pattern/Song (49 nuovi su un file sintetico con eventi in tre song: campi, nome vuoto, tempo, interruttori, song successiva, posizioni con trasposizione negativa, inserimento, eliminazione con compattazione degli eventi seguenti e coda azzerata, spostamento con eventi riordinati, Annulla/Ripristina, limiti di 1 e 256 posizioni, area eventi non riconosciuta, spostamento di pattern che aggiorna una posizione inserita); nuova suite nativa `esx-song-panel-tests` con 37 controlli sulla fixture factory (Song 01 con 18 posizioni e 293 eventi: pattern e trasposizione, inserimento, eliminazione con conferma No/Sì e compattazione dei 1087 eventi successivi, spostamento su/giù, nome, tempo non valido rifiutato, interruttori, song successiva, costruzione di una song vuota, controlli raggiungibili in una finestra piccola, salvataggio e riapertura, Annulla fino al file originale). Confronto indipendente della copia salvata con la fixture: cambiano solo i 15 byte attesi (intestazione della Song 01, lunghezza e terza posizione della Song 11). Collaudo interattivo con mouse reale non eseguito: durante il lavoro lo schermo del Mac era spento e l’app non era catturabile. Non verificati: comportamento sulla ESX-1 di song modificate, Windows/Linux.

## Impostazioni globali

Formato (TABLE13, TABLE26–TABLE28 della MIDI Implementation Korg; area a 0x20 del file): Memory protect, Arp control, Audio In mode, MIDI clock, flag dei messaggi MIDI (bit 0–3 del byte 5), pitch bend 0–24 = −12…+12, tre canali MIDI 0–15, 13 note delle parti, 33 numeri di control change, byte riservati 1 e 56–63, Pattern Set nei byte 64–191. I valori del file factory coincidono con i default delle tabelle Korg (canali 1/2/10, note da C2 per Drum 1, CC 89 per Mod Speed … CC 23 per FX Chain); Memory protect attivo, Audio In stereo, pitch bend +2, tutti i messaggi MIDI abilitati. Il Pattern Set factory ha 20 voci scelte e poi la sequenza 0x14…0x7f; l’organizzazione in 8 gruppi da 16 tasti viene dal manuale ESX-1 (Pattern Set: tasti step e gruppi scelti con Select), non da una tabella Korg.

Motore: `GlobalParameter`, `globalParameter`/`setGlobalParameter`, `globalDrumNote`/`setGlobalDrumNote`, `globalControlNumber`/`setGlobalControlNumber`, `globalControlNumberValid`, `patternSetPattern`/`setPatternSetPattern`; un byte per modifica (solo il bit per i flag MIDI), rifiuti atomici fuori intervallo, valori esistenti fuori intervallo letti come sono. Interfaccia: nuova scheda Globali scorrevole con sezioni Generale, MIDI, Note MIDI delle parti, Control change, Pattern set (gruppo + 16 tasti).

Verifiche: 3989 controlli del motore (51 nuovi: lettura, scritture di un byte o di un bit, conversioni di canali e pitch bend, tabelle, rifiuti, Annulla/Ripristina, byte riservati intatti); nuova suite nativa `esx-global-panel-tests` con 20 controlli sulla fixture factory (valori factory mostrati, interruttori e menu che scrivono un solo byte o bit, gruppo 2 del Pattern Set, scorrimento in una finestra piccola, salvataggio e riapertura, Annulla fino all’originale). Confronto indipendente della copia salvata: differisce dalla fixture solo nel byte 0x70 (posizione 17 del Pattern Set). Collaudo interattivo con mouse reale non eseguito: schermo del Mac spento durante il lavoro. Non verificati: effetto delle impostazioni sulla ESX-1, ordine dei gruppi del Pattern Set, Windows/Linux.

## Prima versione del playback dei pattern — 13 dicembre 2026

Aggiunti `pattern_playback.hpp/.cpp` (snapshot PCM, eventi con frazioni di frame, mixer stereo e renderer indipendente da wx) e `PatternAudioPlayer`, con streaming `AVAudioSourceNode` su macOS e fallback wx di un giro prerenderizzato. Nessun accesso al Document o ai widget dal callback audio. Snapshot invariato fino allo stop; modifiche e cambi di selezione interrompono l’ascolto.

Play/Stop e Loop sopra l’elenco Pattern, posizione battuta/step e cursore arancione con cambio pagina. Anteprima Drum/Keyboard: tempo/Beat/Length/Last step/swing, note e gate con legato (anche gate che si toccano), sample rate differenti, marker, loop mono avanti, reverse one-shot, start point, Play level, livello/pan/accent, stereo con esclusione della parte abbinata e choke Drum 6A/B–7A/B. Curve di livello/pan/accent approssimate, pitch Drum interpolato fra i punti del manuale. Bus 3/4 incluso nel mix stereo. Stretch/Slice/Audio In, roll/glide, EG/filtri/modulazione, motion, FX, Valve Force e playback Song restano da implementare.

Verifica macOS: build Release, 4636 controlli in 10 suite CTest (43 nuovi del playback); 149 controlli nativi Pattern, 38 Song, 20 Globali e 40 forma d’onda. Test sul dispositivo audio: avvio, avanzamento del clock, tre ripetizioni avvio/loop/stop, fine del giro singolo, riavvio e sostituzione. Preparati tutti i 256 pattern factory, renderizzati due giri di A.01 a 48 kHz stereo. Passati i sette verificatori binari indipendenti preesistenti (lettura/export, salvataggio, importazione, sostituzione, eliminazione, trasferimenti e percorsi Unicode). Fixture factory invariata, SHA256 `754d7cc0cbe88becdaa8f3d5c353f20b104d0d525167bd43d781a0e8dd20a445`.

Test AddressSanitizer/UndefinedBehaviorSanitizer sul motore del playback. Controllo dell’app con azioni di accessibilità in background su una copia della fixture: Play/Stop, clock che avanza e pagina della griglia sincronizzata. Corretto lo spazio riservato al contatore dopo aver rilevato una sovrapposizione con la nota dell’anteprima. Le prove del dispositivo e del WAV non attestano qualità sonora o corrispondenza alla ESX-1. Hardware e VM non utilizzati; fallback wx verificato solo sintatticamente.

## Slice singole e dissolvenza nel playback — 13 dicembre 2026

Le parti Drum/Keyboard con una slice singola suonano la regione della tabella delle slice come one-shot, con start point e reverse dentro la regione; All suona il campione intero. Nuovo `Document::sampleSlices`, che legge la tabella com'è salvata: le copie portano la propria, l'audio importato o sostituito non ne ha. Formato ricostruito dai dati di fabbrica (byte 0–3 inizio, 8–11 lunghezza; 4–7 e 12–15 sconosciuti): in tutte le 638 slice di fabbrica inizio + lunghezza resta prima dell'inizio successivo. Una slice inesistente o fuori dall'audio resta muta. Nei pattern factory le parti udibili con una slice singola erano 117 in 80 pattern, tutte mute: ora suonano tutte.

Il renderer non interrompe più di colpo una voce che suona: ripartenza della stessa parte e choke 6A/B–7A/B passano la voce a una coda che sfuma in 2 ms. Prima il salto era fino a 0,24 in un campione; ora il test resta sotto 0,02.

Verifiche macOS: 4649 controlli in 10 suite CTest (13 nuovi del playback: tabella, regione, fine della slice, start point, slice fuori audio, copia e sostituzione del campione, assenza di salti in ripartenza e choke, choke con dissolvenza); 149 controlli nativi Pattern; test del dispositivo audio; test del playback con AddressSanitizer/UndefinedBehaviorSanitizer; preparati e renderizzati tutti i 256 pattern factory (muti solo C.13, solo Accent, e C.24, solo parte Slice). Fixture invariata. Non verificati: ascolto, corrispondenza delle slice con la ESX-1, Windows/Linux.

## Ascolto continuo durante le modifiche — 13 dicembre 2026

Le modifiche non fermano più il playback del pattern. Il pannello, a ogni aggiornamento dell'ispettore (modifiche, Annulla/Ripristina, cambio di selezione, aggiornamenti da altre schede), prepara di nuovo il pattern selezionato e lo passa a `PatternAudioPlayer::update`. Su macOS la nuova versione arriva al callback tramite una casella atomica; `PatternRenderer::replace` la scambia senza allocare né liberare memoria e restituisce la versione ritirata, che il thread della UI libera. Il renderer tiene due generazioni di dati, perché le voci interrotte possano finire di sfumare sulla precedente. La posizione resta sullo stesso step anche cambiando tempo; gli eventi prima del cursore aspettano il giro successivo. `prepare` riusa il PCM invariato dei dati in ascolto: così una parte con lo stesso suono continua senza interruzioni (livello e pan nuovi subito), mentre se cambia campione, regione o reverse la voce sfuma in 2 ms. Selezionare un altro pattern passa a quello dallo stesso step; sulla ESX-1 il cambio avviene a fine pattern.

Il cursore della griglia segue la pagina solo finché è quella mostrata. L'app ferma il playback solo per Stop, fine del giro singolo, cambio o chiusura della libreria e ascolto di un campione o di una parte. Il fallback wx (Windows/Linux) non può scambiare i dati in un flusso già avviato: riparte dall'inizio a ogni modifica.

Verifiche macOS: 4683 controlli in 10 suite CTest (34 nuovi del playback: flusso identico con lo scambio di dati uguali in 10 punti, compresi eventi e confini del giro; posizione e cambio di tempo; step aggiunti prima e dopo il cursore; voce che continua o sfuma; fine del giro singolo; restituzione della generazione ritirata; riuso del PCM e sua esclusione dopo una sostituzione; rifiuto di dati non validi); playback anche con AddressSanitizer/UndefinedBehaviorSanitizer; test del dispositivo audio con 200 aggiornamenti in sequenza, clock che continua e rifiuto di dati non validi senza fermare l'ascolto; 158 controlli nativi Pattern (pagina che resta o riprende a seguire, refresh, modifica del tempo, Annulla e cambio di pattern senza stop, nessuna modifica al documento, errore di aggiornamento, stop allo scaricamento della libreria), 38 Song e 20 Globali. Prova sull'app con azioni di accessibilità in background, su una copia della fixture: Play di A.01, cambio ad A.02, Taglia parte e Annulla dal menu durante l'ascolto; il playback continua e il contatore avanza senza ripartire; Stop ripristina i controlli. Le modifiche della scheda Campioni arrivano al playback tramite `updateDocumentState`: percorso non provato sull'app. Fixture invariata. Non verificati: ascolto reale, Windows/Linux.

## Roll e Amp EG nel playback — 13 dicembre 2026

Roll (manuale Korg p.42 e p.48): le parti con Roll attivo suonano in ogni step 2, 3 o 4 colpi secondo il Roll Type del pattern, distribuiti in modo uniforme nella durata effettiva dello step (lo swing allunga gli step pari e accorcia i dispari). Le ripetizioni Keyboard sono marcate `retrigger`: ripartono anche se i gate si sovrappongono e il gate viene limitato all'intervallo del roll. Amp EG (manuale p.48; MIDI Implementation TABLE6/7 bit 4: 0 = Gate, 1 = EG): parte con la nota e non riparte sulle note legate; Gate tiene il livello pieno e chiude dopo l'EG Time con la dissolvenza di 2 ms, EG decade in modo esponenziale fino a −60 dB all'EG Time. Korg non documenta la durata dell'EG Time: `ampEgSeconds` usa una curva esponenziale da 10 ms (0) a circa 5 s (126), con 127 = nessun taglio, valore di 802 delle 1474 parti factory con step (quasi tutte Gate). Corretto anche il loop: per il manuale (p.41) le parti Drum lo ignorano e suonano one-shot; prima veniva applicato.

Verifiche macOS: 4697 controlli in 10 suite CTest (14 nuovi del playback: Gate a 127, 2/3/4 colpi per step, spaziatura con lo swing, roll Keyboard riattaccato e gate limitato, loop ignorato dai Drum e mantenuto dai Keyboard, curva e lettura di EG Time e Amp EG, Gate che tiene e chiude senza clic, decadimento esponenziale a −60 dB, EG non riavviato in legato e riavviato su nota nuova); playback con AddressSanitizer/UndefinedBehaviorSanitizer; 158 controlli nativi Pattern, 38 Song, 20 Globali; test del dispositivo audio; fallback wx compilato. Tutti i 256 pattern factory preparati e renderizzati: nessun clipping, 961 colpi di roll, muti solo C.13 e C.24. Fixture invariata. Non verificati: ascolto, durata reale dell'EG Time, decadimento dei colpi del roll e accent sul roll sulla ESX-1, Windows/Linux.

## Parte Slice nel playback — 13 dicembre 2026

La parte Slice (riga 13) entra nell'anteprima. Per il manuale Korg (p.30 e p.41) ogni step suona la slice corrispondente alla sua posizione e resta muto se non ce n'è una; il formato non è documentato. Dai dati factory: il byte 39 dell'intestazione mono vale quasi sempre Stretch step + 1 ed è letto come numero di step coperti dal campione (eccezioni: EPPhrase, Voice-14, campioni FR); ogni slice è associata allo step più vicino al suo inizio (`round(inizio × step ÷ durata)`). Fra i modelli provati è quello che fa cadere più step accesi delle parti Slice factory su una slice: 89,6% (5501/6142), contro 68,8% con il troncamento e 88,3% con la potenza di due successiva. Se due slice cadono sullo stesso step vince la prima (7 casi). Gli step si contano dall'inizio del pattern modulo gli step del campione. Ogni evento porta la regione della slice; il renderer passa a 14 parti e ogni voce ricorda la propria regione, così le parti Drum/Keyboard restano invariate. La parte suona one-shot con pitch Drum, start point dentro la slice, reverse, roll, accent e Amp EG.

Limiti: rimappaggio degli step con Beat diverso da quello della frase (manuale p.30) e caso «Last Step non specificato» non riprodotti; casi deboli come B.58 (GtrLP-2, 0 step su 10) e A.20 (Voice-8). Da confrontare con la ESX-1.

Verifiche macOS: 4709 controlli in 10 suite CTest (12 nuovi del playback: byte 39 e step delle slice con arrotondamento, limite e collisione; eventi con regione, step muti e ripetizione modulo; one-shot; fine della slice nel rendering; start point; roll; copia del campione; campione senza step muto; regione nel renderer e rifiuto di una regione fuori audio); playback con AddressSanitizer/UndefinedBehaviorSanitizer; 158 controlli nativi Pattern, 38 Song, 20 Globali; test del dispositivo audio; fallback wx compilato. Tutti i 256 pattern factory preparati e renderizzati: nessun clipping, eventi Slice in 100 pattern, muto solo C.13 (solo Accent; C.24 ora suona). Fixture invariata. Non verificati: ascolto, corrispondenza con la ESX-1, Windows/Linux.

## Filtri ed EG del filtro nel playback — 13 dicembre 2026

Ogni voce passa per il filtro della sua parte (manuale p.49–50; TABLE6/7 byte Filter Type, Cut Off, Resonance, EG Intensity): LPF, HPF, BPF e BPF+ a due poli, con un filtro a variabili di stato trapezoidale per canale, stabile anche con il cutoff in movimento. Korg non documenta le curve: cutoff esponenziale da 20 Hz a 20,48 kHz (`filterCutoffHz`), Q da 0,5 a 15 (`filterDamping`), BPF a guadagno unitario al centro, BPF+ = suono originale + banda. L'EG del filtro parte con la nota, non riparte in legato (p.49), sposta il cutoff di EG Int (±63 = tutta la scala) e torna in modo esponenziale entro l'EG Time condiviso con l'Amp EG; EG Time 127 mantiene lo spostamento. Un LPF aperto (127) o un HPF a 0 senza EG viene saltato, così il suono resta identico. Le modifiche di filtro durante l'ascolto arrivano alla voce che suona. Fra le 1817 parti factory con step, 174 LPF chiusi, 127 HPF aperti, 22 BPF, 90 BPF+ e 196 EG Int diversi da zero; nell'anteprima 337 parti passano per il filtro.

Verifiche macOS: 4729 controlli in 10 suite CTest (20 nuovi del playback: curve, lettura dei parametri e salto del filtro aperto, EG Int 0/1 = −63, LPF/HPF/BPF/BPF+ su un seno a 6 kHz, canali stereo filtrati separatamente, EG che apre e richiude, EG Time 127, EG non riavviato in legato e riavviato su nota nuova, cutoff nuovo applicato alla voce in ascolto, rifiuto di tipo e smorzamento non validi); playback con AddressSanitizer/UndefinedBehaviorSanitizer; 158 controlli nativi Pattern, 38 Song, 20 Globali; test del dispositivo audio; fallback wx compilato. Tutti i 256 pattern factory renderizzati: nessun clipping né valore non finito, muto solo C.13; con i filtri 16 pattern cambiano livello di oltre 1 dB (massimo 3,3 dB, B.38). Carico di rendering medio 0,26% di un core (massimo 0,73%, B.57). Fixture invariata. Non verificati: ascolto, curve e distorsione reali della ESX-1, Windows/Linux.

## Modulazione e glide nel playback — 13 dicembre 2026

Modulazione per voce, calcolata a ogni campione (manuale p.48–49; TABLE6/7 Mod Type, Mod Dest, Mod Speed, Mod Depth, BPM Sync): LFO Saw, Square, Triangle e S&H bipolari, EG da 1 a 0 in un ciclo; destinazioni Pitch (±12 semitoni a profondità piena), Cutoff (±63, con il filtro attivato anche se aperto), Amp (livello da zero al doppio) e Pan. La fase riparte con ogni nota, non con le note legate (p.48); S&H usa un generatore deterministico, quindi il flusso non dipende dalla dimensione dei blocchi. Velocità libera 0,1–30 Hz esponenziale; BPM Sync da 8/1 a 1/64 di nota intera in 20 passi uguali. Glide Keyboard (p.48): sulle note legate il pitch scivola linearmente in semitoni, 127 = 4 step del pattern; Glide Off cambia pitch senza riattaccare; i roll lo escludono perché riattaccano sempre.

Fra le parti factory con step, 265 usano la modulazione: 132 EG, 79 Triangle, 32 S&H, 13 Saw e 9 Square; destinazioni 129 Amp, 56 Pan, 53 Cutoff e 27 Pitch. 70 parti usate hanno EG→Amp +63 a velocità 127, spesso su tutte le Drum di un pattern (B.34 «Techno1»). Lette come decadimento, le taglierebbero a 33 ms. Per questo l'EG verso Amp è applicato come accento dell'attacco, coerente con il manuale («l'effetto è massimo all'inizio della nota, poi diminuisce») e con le altre destinazioni. 50 parti Keyboard usano il glide.

Stime da confrontare con la ESX-1: curve di velocità, divisioni intermedie di BPM Sync, portata della profondità, lettura di EG→Amp, forma che non riparte con la nota (indicata nel manuale da un'icona), durata del glide.

Verifiche macOS: 4749 controlli in 10 suite CTest (20 nuovi del playback: curve di velocità, sincronizzazione e glide; lettura dei parametri e attivazione del filtro per la destinazione Cutoff; LFO Square su Amp anche con profondità negativa; EG su Amp positivo e negativo; Pan; EG su Pitch; LFO su Cutoff; S&H costante per ciclo e indipendente dai blocchi; fase conservata in legato e riavviata su nota nuova; glide, Glide Off e nota non legata; rifiuto di tipo e ciclo non validi); playback con AddressSanitizer/UndefinedBehaviorSanitizer; 158 controlli nativi Pattern, 38 Song, 20 Globali; test del dispositivo audio; fallback wx compilato. Tutti i 256 pattern factory renderizzati: nessun clipping né valore non finito, muto solo C.13. Con modulazione e glide 27 pattern cambiano livello di oltre 1 dB (25 più forti, massimo +5,8 dB in C.14, dove un EG lento su Amp si riavvia a ogni slice). Carico di rendering medio 0,28% di un core (massimo 0,77%, B.57). Fixture invariata. Non verificati: ascolto, corrispondenza con la ESX-1, Windows/Linux.

## Motion sequence nel playback — 13 dicembre 2026

Le motion sequence delle parti e dell'Accent suonano (manuale p.68–69). TrigHold: ogni nota prende i valori registrati sul suo step; le note con gli stessi valori condividono una variante della parte (`PatternPlayback::sounds`, indicata da `Event::sound`), così il renderer resta senza allocazioni. Smooth: i parametri continui (Pitch, Cutoff, Resonance, EG Int, Level, Pan, EG Time, Mod Speed, Mod Depth) diventano curve di 128 step (`PatternPlayback::curves`) valutate a ogni campione dalla voce, in modo lineare fra uno step e il successivo; i parametri a scatti restano per nota come prescrive il manuale, start point e glide agiscono all'attacco. Uno step senza valore mantiene l'ultimo valore registrato, ripartendo dalla fine del pattern. Il pitch delle parti Drum ora è applicato dalla voce invece che dall'evento, perché la motion lo può muovere durante la nota. Una curva di cutoff tiene attivo il filtro anche quando il knob lo lascia aperto. Le motion degli effetti restano da collegare agli effetti.

Nei pattern factory 87 pattern hanno motion di parti attive nell'anteprima: 124 curve Smooth (53 Cutoff, 21 Pan, 11 Pitch, 11 EG Time, 7 Resonance, 7 Mod Depth, 6 EG Int, 4 Level, 4 Mod Speed) e 178 varianti per nota; in 49 pattern il giro cambia di oltre l'1% dell'energia rispetto ai soli knob.

Verifiche macOS: 4774 controlli in 10 suite CTest (25 nuovi del playback: TrigHold per step con valore mantenuto e ripresa dalla fine, varianti condivise, Motion Off, curva Smooth del livello e suo ascolto durante la nota, switch per nota anche in Smooth, filtro attivo con curva di cutoff, roll e start point per step, curva di pitch, motion del livello Accent, motion degli effetti ignorata, scambio dei dati identici durante l'ascolto senza differenze, rifiuto di curve e varianti non valide); playback con AddressSanitizer/UndefinedBehaviorSanitizer; 158 controlli nativi Pattern, 38 Song, 20 Globali; test del dispositivo audio; fallback wx compilato. Tutti i 256 pattern factory renderizzati: nessun clipping né valore non finito, muto solo C.13. Carico di rendering medio 0,38% di un core (massimo 0,90%, B.57). Fixture invariata. Non verificati: ascolto, risoluzione e interpolazione reali della ESX-1, Windows/Linux.

## Effetti nel playback, prima tappa — 13 dicembre 2026

Il renderer ha ora tre bus d'effetto oltre all'uscita L/R (manuale p.51 e schema a blocchi p.105): ogni parte con FX Send va all'effetto di FX Select, salvo le parti sull'uscita 3/4 (p.48); FX1, FX2 e FX3 sono processati in ordine e FX Chain manda l'uscita di uno nel successivo. FX Send e FX Select seguono anche la motion per nota; Edit 1 ed Edit 2 seguono la motion dell'effetto in modo continuo. Un effetto è attivo solo se riceve suono (da una parte o dalla catena). `PatternEffect` (nuovo `pattern_effects.*`) alloca linee di ritardo (2 s) e reti di riverbero alla costruzione del renderer; nel callback non alloca e azzera i buffer solo quando cambia il tipo. Suonano Reverb (Freeverb), BPM Sync Delay (incrociato, 14 divisioni), Mod Delay (ritardo a tempo con LFO ±2 ms), Phaser (6 stadi allpass) e Compressor (4:1, soglia fino a −40 dB, make-up fino a +7,5 dB); gli altri 11 tipi passano il suono. Nei 256 pattern factory l'anteprima attiva 378 effetti (che ricevono suono); i cinque tipi implementati sono 261 di questi.

Il make-up del compressore era inizialmente di +15 dB al massimo: con un attacco lento i transienti di C.14 e C.15 superavano il fondo scala. Dimezzato, nessun pattern factory va in clipping (picco massimo 0,92, C.14).

Verifiche macOS: 4798 controlli in 10 suite CTest (24 nuovi del playback: divisioni del delay; lettura di FX Send/Select, catena, uscita 3/4 e motion degli effetti; eco incrociata del BPM Sync Delay con feedback 0,75; indipendenza dalla dimensione dei blocchi; Depth 0 neutro; Mod Delay; coda del Reverb e Level 0; Compressor neutro a Sens 0 e riduzione a Sens 127; Phaser neutro a Depth 0 e attivo a 127; tipo non implementato neutro; catena 1→2; curva di motion sull'Edit; scambio dei dati identici senza perdere lo stato degli effetti; rifiuto di tipo e catena non validi); playback con AddressSanitizer/UndefinedBehaviorSanitizer, anche su 150 pattern factory con effetti e uno scambio di dati durante il rendering; 158 controlli nativi Pattern, 38 Song, 20 Globali; test del dispositivo audio; fallback wx compilato. Tutti i 256 pattern factory renderizzati: nessun clipping né valore non finito, muto solo C.13. Carico di rendering medio 0,67% di un core (massimo 1,7%, C.05). Fixture invariata. Non verificati: ascolto, corrispondenza con gli effetti della ESX-1, Windows/Linux.

## Effetti nel playback, seconda tappa — 13 dicembre 2026

Suonano anche gli altri 11 tipi, scritti sulla descrizione del manuale (p.52–55): Short Delay (ritardo incrociato da 1 a 500 ms), Grain Shifter (intervalli della tabella del manuale sincronizzati agli step, grana copiata in un buffer proprio e ripetuta), Cho/Flg (da chorus a flanger con Depth), Ring Mod (20 Hz – 14 kHz), Talking Mod (tre formanti delle vocali a-e-i-o-u con spostamento di ±1 ottava), Pitch Shifter (±2400 cent, due letture incrociate in 50 ms), Distortion (saturazione morbida), Decimator (tenuta da 1 a 64 frame, da 16 a 1 bit), EQ (shelving a 200 Hz e 5 kHz, ±15 dB), LPF e HPF (curve del filtro delle parti). Agli effetti arriva anche la durata dello step del pattern, che serve al Grain Shifter. Tutti i 378 effetti che ricevono suono nei pattern factory ora sono processati; il picco più alto è 0,97 in A.19, dove l'EQ alza bassi e alti di circa +10 e +8 dB sulle Drum.

Verifiche macOS: 4816 controlli in 10 suite CTest (18 nuovi del playback: Short Delay; tabella e ripetizione della grana del Grain Shifter e Balance 0 neutro; Cho/Flg; Ring Mod neutro a Balance 0 e a 20 Hz; formanti del Talking Mod; Pitch Shifter +1200 cent e Balance 0; Distortion limitata e mono, Level 0 muto; Decimator neutro a 0/0 e muto a 1 bit su un suono debole; EQ piatto a 64/64, −15 dB sui bassi, alti amplificati; LPF e HPF); playback con AddressSanitizer/UndefinedBehaviorSanitizer, anche su 150 pattern factory con effetti e uno scambio di dati; 158 controlli nativi Pattern, 38 Song, 20 Globali; test del dispositivo audio; fallback wx compilato. Tutti i 256 pattern factory renderizzati: nessun clipping né valore non finito, muto solo C.13. Carico di rendering medio 0,73% di un core (massimo 1,6%, A.11). Fixture invariata. Non verificati: ascolto, corrispondenza con gli effetti della ESX-1, Windows/Linux.

## Valve Force nel playback — 13 dicembre 2026

La valvola della ESX-1 si regola con la manopola TUBE GAIN (manuale p.42), che non è salvata nel file: per questo l'anteprima ha un cursore «Tube» da 0 a 10 accanto a Loop, valido solo per la sessione e non considerato una modifica del documento. A 0, la posizione abituale, il suono resta identico. Salendo, una saturazione asimmetrica (tanh con un piccolo bias) arrotonda i picchi e raddoppia al massimo i suoni deboli; il valore cambia con una rampa di 20 ms e un filtro anti-continua a 10 Hz toglie lo spostamento dovuto all'asimmetria. Agisce solo sull'uscita L/R dopo gli effetti; le parti sull'uscita 3/4 vengono sommate dopo, pulite, come sullo strumento. Il modello è stimato: Korg non documenta la curva della valvola.

Verifiche macOS: 4824 controlli in 10 suite CTest (8 nuovi del playback: Tube 0 neutro; suoni deboli raddoppiati e picchi limitati senza invertire l'ordine della forma d'onda; parti 3/4 marcate ed escluse; suono debole più forte nel render; rampa senza salti al cambio di valore; valori sopra 1 rifiutati); playback con AddressSanitizer/UndefinedBehaviorSanitizer; 160 controlli nativi Pattern (cursore a 0 all'avvio, aggiornamento del pattern in riproduzione), 38 Song, 20 Globali; test del dispositivo audio; fallback wx compilato. Tutti i 255 pattern factory che suonano renderizzati con Tube al massimo: livello medio +4,43 dB, picco più alto 0,696, nessun valore non finito. Fixture invariata. Non verificati: ascolto, confronto con la valvola della ESX-1, Windows/Linux.

Impaginazione a 760×520, controllata dopo il commit sulla scheda Pattern ferma: Play pattern, Loop e il cursore Tube stanno su una riga dentro la colonna, «Anteprima software» resta leggibile, elenco, sequencer, ispettore ed effetti restano visibili con le loro barre di scorrimento. Per non portare la finestra in primo piano, il controllo è stato fatto in background con una copia temporanea dell'app, identica al commit tranne la dimensione iniziale fissata a 760×520, su una copia della fixture. Non controllati a questa dimensione: la riga durante la riproduzione («Stop pattern») e il cursore mosso.

## Parti Stretch nel playback — 13 dicembre 2026

Le parti Stretch 1 e 2 suonano (manuale p.31 e p.46). Un campione con Stretch step attivo dura quei sedicesimi al tempo del pattern e mantiene l'altezza; il Pitch cambia l'altezza e non la durata. Ogni step riparte dallo start point, one-shot come una Drum, con reverse, roll, Amp EG, filtro, modulazione, motion ed effetti. Un campione stereo su Stretch 1 suona in stereo e rende muta Stretch 2; senza Stretch step la parte non suona. La lettura dello Stretch step (valore memorizzato + 1 sedicesimi, dal marker Inizio al marker Fine) è confermata dai 50 campioni Stretch di fabbrica, che danno tempi originali tondi. Korg non documenta l'algoritmo: l'anteprima usa due grani da 40 ms sovrapposti a metà con finestre di Hann, allineati per somiglianza entro 10 ms (WSOLA). Al tempo originale con Pitch al centro il campione esce identico. I testi dell'anteprima e del menu Stretch step sono aggiornati.

Verifiche macOS: 4845 controlli in 10 suite CTest. I 21 nuovi controlli del playback riguardano: velocità di stretch dallo Stretch step e dal tempo; parte muta senza Stretch step; stereo su Stretch 1 con Stretch 2 muta; uscita identica a velocità 1; durata dimezzata e raddoppiata con l'altezza conservata; livello costante entro il 5% a 0,5× e 0,7×; Pitch che cambia l'altezza e non la durata; reverse; stereo; valori non validi rifiutati. Il controllo sul livello è stato verificato anche al contrario: senza l'allineamento dei grani il test fallisce, perché a 2× il livello cala del 25%. Altre verifiche: playback con AddressSanitizer/UndefinedBehaviorSanitizer, anche sulle 228 parti Stretch di fabbrica renderizzate da sole e sui 150 pattern con effetti; controlli nativi dell'interfaccia; test del dispositivo audio; fallback wx compilato. Tutti i 256 pattern factory renderizzati senza clipping né valori non finiti, muto solo C.13. Nei pattern di fabbrica suonano 228 parti Stretch (3851 note) stirate da 0,26× a 2,3×; il picco delle sole parti Stretch è 0,37 (B.48). Il carico di rendering medio sale da 0,73% a 1,10% di un core (massimo 2,2%, B.52). Fixture invariata. Non verificati: ascolto, confronto con lo stretch della ESX-1 (qualità dei transienti, Pitch sulle parti Stretch), Windows/Linux.

## Selezione e appunti dei blocchi di step — 13 dicembre 2026

Sviluppo isolato sul branch `feature/step-blocks`, nel worktree `/Users/giovanni/orca/workspaces/open-electribe/step-blocks`, base `3a55954`, senza modificare il worktree e la build dell’agente impegnato sul timestretch.

Motore: `src/step_block.cpp`, tipi `StepBlockRegion`/`StepBlock` e API `copyPatternStepBlock`, `clearPatternStepBlock`, `patternStepBlockPasteProblem`, `pastePatternStepBlock`. Rettangoli fino a 16 righe × 128 step; colonne musicali che saltano Last step, limiti entro Length, compatibilità per formato della riga (trigger, Keyboard, Audio In), snapshot indipendente dal documento sorgente. Paste/Clear atomici tramite la cronologia comune e scrittura dei soli bit/byte previsti. Clear/Taglia conservano nota e gate; Incolla conserva anche i dati degli step spenti. Incolla sovrapposto corretto, nessun troncamento, nessuna modifica a PCM, assegnazioni, parametri o motion.

Interfaccia: Maiusc+trascina/clic/frecce/Pagina su/giù, bordi viola e indicatori delle battute; contatore del blocco e controlli Nota/Gate singoli disabilitati per selezioni multiple. Alt+clic e frecce per il cursore di destinazione; primo clic dopo una selezione senza modificare il dato. Cmd/Ctrl+C/X/V/A, Canc/Backspace ed Esc, comandi contestuali e instradamento di Modifica in base al focus. Clipboard interna persistente fra pattern e librerie. Il cambio pagina automatico del playback è sospeso durante la selezione. Incolla/Taglia e Annulla aggiornano il playback senza fermarlo.

Verifiche sulla base `3a55954`: 122 controlli del motore dei blocchi (nuova suite CTest), inclusi confronto indipendente dell’intero file con una mappa separata degli offset, tutti i formati di riga, blocco massimo, limiti/maschere, no-op, sovrapposizioni, appunti fra documenti, rifiuti atomici e punto di salvataggio; stessi controlli con ASan/UBSan. Altri due controlli su fixture factory: incolla di Drum/Keyboard in D.64, salvataggio e riapertura con confronto dell’intero file. 85 controlli nativi nuovi del pannello (gesti mouse sintetici, tastiera, appunti, selezione fra battute, finestre piccole e aggiornamento del playback), più le suite native preesistenti (160 Pattern, 38 Song, 20 Globali, 40 forma d’onda) e test nativo del dispositivo audio. Passati i sette verificatori binari preesistenti. Fixture originale invariata. Nessun test nelle VM o sulla ESX-1. Il controllo manuale con il puntatore sulla build completa non è stato eseguito: la finestra era su un’altra Scrivania e il controllo in background lo ha rifiutato; i gesti sono coperti dai test nativi con eventi wx sintetici.


Integrazione in `main` con lo stretch di `06be303`: conflitto limitato alle sezioni aggiunte a questo documento, conservate entrambe; codice DSP dello stretch invariato. Build Release completata, 11 suite CTest passate (4967 controlli), rieseguiti i test nativi dei blocchi, del pannello Pattern e del dispositivo audio con aggiornamenti durante l’ascolto.

## Editor manuale delle slice — 13 dicembre 2026

Sviluppato su `feature/slice-editor`, base `10aa420`, worktree `/Users/giovanni/orca/workspaces/open-electribe/slice-editor`; main e i worktree del timestretch e dei blocchi non modificati.

`src/sample_slices.cpp` aggiunge override di soli metadati (3 byte dell’intestazione e tabella mono da 2048 byte), composti dopo i repack audio. La cronologia registra questi override insieme ai byte dei riferimenti Drum/Keyboard. Confini inclusivi, divisione interna, unione della successiva anche attraverso un intervallo vuoto, creazione manuale su mono e durata 1–128 step; limite 128 regioni, rifiuto atomico di sovrapposizioni, regioni vuote e fuori audio. Trasferimenti, appunti, sostituzione, eliminazione e punto di salvataggio compongono i nuovi override e li ripristinano con Annulla. PCM e header audio non riscritti per le sole slice.

`src/slice_panel.hpp` è un pannello scorrevole dentro il dialogo aperto da Modifica o dal menu contestuale del campione mono. `WaveView` aggiunge regioni numerate, selezione via clic, due marker della regione selezionata, limiti ai vicini e cursore del taglio; la modalità campione resta invariata. Lista con durata e step stimato, ascolto one-shot con Play level, confini numerici, divisione/unione, durata, creazione e undo/redo locali alla sessione del dialogo (cronologia globale conservata). Prima della rinumerazione si mostra l’elenco dei riferimenti interessati; All e riferimenti pendenti restano intatti. Una parte assegnata alla slice divisa segue la metà sinistra; una assegnata alla slice assorbita segue l’unione. La parte Slice conserva i trigger e usa la mappatura software esistente.

Limite del formato: i word delle slice a +4 e +12 restano sconosciuti, come nei lettori pubblici preesistenti. Confini e durata preservano i byte opachi; la divisione copia quelli della regione sorgente nella nuova metà, l’unione conserva quelli della sinistra e i record successivi completi; l’ultimo record liberato resta inattivo. Creazione senza metadati hardware: word opachi a zero. Non dichiarata la compatibilità fisica di questi metadati; prova ESX-1 rimandata come concordato. Nessun rilevamento automatico dei transienti in questa tappa.

Verifiche: build Release macOS, 12 suite CTest; 320 nuovi controlli core delle slice, 50 controlli nativi dell’editor e 343 controlli nativi delle schermate esistenti, test del dispositivo audio e avvio completo in locale C. Sette verificatori binari preesistenti e `tests/check_slices.py`, che ricostruisce indipendentemente tutti i byte della copia prodotta dal test nativo. 53 campioni factory con 638 slice verificati per confini, split, merge, rinumerazione, serializzazione, PCM invariato e undo esatto; preparati nuovamente tutti i 256 pattern. Suite CTest e controlli factory delle slice con ASan/UBSan. Fixture originale invariata. Nessun collaudo soggettivo audio, hardware o VM Windows/Kali.

Integrazione di `afddd02` in `main`: merge senza conflitti; build Release della directory principale completata, 12 suite CTest passate (5287 controlli), 50 controlli nativi slice e confronto binario indipendente della copia salvata, 40 controlli nativi della forma d’onda, test del dispositivo audio e avvio completo in locale C. Fixture invariata; artefatti e report in `build/` della directory principale.

## Nuova libreria — 13 dicembre 2026

File › Nuova libreria… (Cmd/Ctrl+N) crea un file ESX vuoto per ESX-1 o ESX-1SD. Prima chiede di salvare o scartare le modifiche aperte, poi il modello e il nome del file. Il file viene scritto, riletto per verifica e aperto; un file esistente non viene mai sostituito. Contiene: nessun campione, 256 pattern Init con le parti su Off, 64 song vuote, Pattern Set A.01–B.64, impostazioni globali come nelle librerie Korg esaminate (Memory Protect disattivato), note Drum e controller ai valori predefiniti delle tabelle MIDI Korg.

Il formato vuoto è ricavato dai file disponibili sul computer, letti senza modificarli. Le librerie ESX-1 (Factory, Chronic-Interactive, Two-Lone-Swordsman, ES1) hanno tutte la stessa firma `05 26 79 A4 00 01 00 00` / `87 14 6F 2A "01000000"`; quelle ESX-1SD (Factory SD, Blank) la firma `5F 0F 40 B5 00 02 00 02` / `09 D6 14 0A "02000000"`. È quindi una firma di modello, non un checksum. Rispetto al Blank SD, il file generato coincide in intestazioni, impostazioni globali, song, intestazione dei campioni e chiusura dell'area audio. Differisce dove il Blank conserva residui di memoria (aree non usate, slot vuoti, slice, Pattern Set) e nei pattern: quelli del Blank hanno nome vuoto, cassa in quattro sulla Drum 1 e campione 000, mentre qui si usa il pattern Init dell'app con parti su Off. Il generatore è in un file a parte (`src/new_library.cpp`); in `esx.hpp`, `app.cpp` e `CMakeLists.txt` le aggiunte sono piccole, per limitare i conflitti con gli altri worktree.

Verifiche macOS: 5000 controlli in 12 suite CTest. La nuova suite `esx_new_library` ha 33 controlli: contenuto di entrambi i modelli, firme scritte nel test indipendentemente dal codice, formati diversi solo nelle firme, file identico a ogni creazione, firma sconosciuta riconosciuta come tale, salvataggio e rilettura, rifiuto di sostituire un file esistente, importazione di un campione mono e uno stereo con assegnazione in un pattern, poi salvataggio e rilettura. La suite passa anche con AddressSanitizer/UndefinedBehaviorSanitizer. Altre verifiche: controlli nativi Pattern 160, Song 38, Globali 20; fallback wx compilato; fixture e Blank.esx invariati. Non verificati: il dialogo nell'app (lo schermo era bloccato), il caricamento sulla ESX-1 e sulla ESX-1SD, Windows/Linux.

Integrazione con l’editor delle slice (`147300e`): conflitti solo nelle righe aggiunte in `CMakeLists.txt`, `HANDOFF.md` e in questo documento, conservate entrambe le parti. Build Release completata, 13 suite CTest passate (5320 controlli), 393 controlli nativi UI (160 Pattern, 85 blocchi di step, 50 slice, 38 Song, 20 Globali, 40 forma d’onda), suite della nuova libreria con ASan/UBSan sul codice unito. Fixture invariata.

## Playback delle Song — 13 dicembre 2026

Sviluppo isolato su `feature/song-playback`, base `84e7fb9`, worktree `/Users/giovanni/orca/workspaces/open-electribe/song-playback`. Main e gli altri worktree non modificati.

`src/song_playback.*`: preparazione di tutte le posizioni raggiungibili, rilevamento dei cicli Next Song, cache delle istantanee e PCM condiviso, segmenti ai confini degli eventi di controllo/tempo/mute. Tempo lock, mantenimento del tempo sui pattern ripetuti, trasposizione solo Keyboard, Mute hold, Solo e reset dei controlli quando cambia pattern. Eventi letti dai byte effettivi con `Document::songEvents`, ora API pubblica in sola lettura. Supportate note registrate (ordine delle parti della TABLE18/19 convertito in righe del renderer), gate a 16 bit, Accent, controlli delle parti e FX, Motion status/SW, FX Chain, mute/solo e tempo. Priorità sugli step/motion del pattern e interpolazione Smooth dei controlli; ultimo valore mantenuto, senza ritorno al primo al termine della posizione. Dati mascherati conservati e ignorati nell’ascolto. Nessuna modifica a Document, cronologia o PCM. Limite di 256 MiB ai metadati preparati.

`PatternPlayback::Options` porta solo override di ascolto. `PatternRenderer::transition` prende in prestito istantanee immutabili vive per l’intero ascolto: nessuna copia, allocazione o distruzione nel callback. Tempo frazionario accumulato senza arrotondare ogni posizione; gate delle note tenute ridimensionati al cambio di tempo. Code delle voci con dissolvenza, code FX mantenute anche togliendo la mandata e azzerate al cambio tipo. Una prova delle Song a 8 kHz ha esposto l’instabilità del filtro shelf alto dell’EQ sopra Nyquist: la frequenza è ora limitata a 0,45 × sample rate, con regressioni a 8, 11,025 e 48 kHz.

`src/song_audio_macos.mm`: streaming AVAudioSourceNode e cursore atomico coerente di Song/posizione/pattern/step. `src/song_audio_wx.cpp`: fallback con un passaggio prerenderizzato e successivo loop, file temporanei eliminati allo stop, limite 10 minuti. `SongPanel`: Play/Stop/Loop sopra l’elenco, cursore e selezione che seguono l’ascolto; fine, errore e scaricamento ripristinano i controlli. Modifiche, selezione manuale, cambio scheda/documento, ascolto di altro audio e chiusura fermano la Song; nessun aggiornamento dal vivo in questa tappa. L’integrazione prende il valore Tube corrente dal pannello Pattern e impedisce ascolti simultanei.

Formato: il manuale (p.76–81) stabilisce priorità degli eventi e Smooth, Note offset solo Keyboard, Tempo lock/Mute hold e Next Song. Le TABLE17–21 descrivono gli eventi. Nei file factory i 216 eventi tempo hanno BPM interi, shift 7 e minimo/massimo 20/300, mentre il diagramma MIDI indica 6 bit frazionari: si usa il formato osservato (frazioni a 7 bit da verificare). Gate estesi: prosecuzione delle fasce di quarti/mezzi/interi del gate; la tabella contiene intervalli numerici non coerenti ai valori alti, da verificare sullo strumento. Note di performance già registrate non riapplicano Roll/Swing. Audio In resta escluso, DSP approssimato come per Pattern. Nessun collaudo hardware o nelle VM, come concordato.

Verifiche macOS: build Release e **5390 controlli in 14 suite CTest**, di cui 67 della nuova suite Song e 3 nuove regressioni EQ; tutte le suite anche con ASan/UBSan, poi ricontrollati renderer Pattern/Song con sanitizzatori sulle ultime modifiche alle code FX. **412 controlli nativi UI**: 160 Pattern, 85 blocchi, 50 slice, 57 Song (19 nuovi sul trasporto), 20 Globali, 40 forma d’onda. Test del dispositivo audio per entrambe le modalità: attraversamento dei collegamenti Song, tre fini/riavvii, Loop, ciclo con prefisso, stop ripetuto e rifiuto di un grafo invalido; Pattern e i suoi aggiornamenti dal vivo restano funzionanti. Passati i sette verificatori binari preesistenti e quello della copia slice; avvio completo dell’app in locale C e controllo sintattico del fallback wx.

Fixture factory: preparate tutte le 64 Song; renderizzato un giro della catena ciclica 01→02→03→04→01 (56 posizioni, 831 segmenti, 817,358 secondi), a 8 kHz e 48 kHz, con eventi e cambi di tempo. Solo campioni finiti, picco d’uscita 0,9366 a 8 kHz e 1,0 a 48 kHz (il renderer limita l’uscita; non è una prova di assenza di saturazione). SHA-256 dell’originale invariato: `754d7cc0cbe88becdaa8f3d5c353f20b104d0d525167bd43d781a0e8dd20a445`. Test core includono tutti i 64×256 posti, cache condivisa, timing con frazioni di frame, confini dei gate estesi, priorità e Smooth, gate tenuti attraverso cambi tempo, code FX anche attraverso una nuova catena, rendering indipendente dal blocco e zero allocazioni/deallocazioni durante transizioni e loop. Report e app nel `build/` del worktree. Nessun ascolto soggettivo, collaudo hardware o VM.

Integrazione di `633e85c` in `main`: merge senza conflitti; build Release della directory principale completata, 14 suite CTest passate (5390 controlli), 57 controlli nativi Song e 160 Pattern, test del dispositivo audio per Song e Pattern, avvio completo in locale C. Fixture originale invariata. App e report in `build/` della directory principale.

## Ricalcolo dei metadati delle slice — 14 dicembre 2026

Sviluppo su `feature/slice-tail-metadata`, base `bdbd68d`, worktree
`/Users/giovanni/orca/workspaces/open-electribe/slice-tail`; main e il worktree
hardware `claude` non modificati.

Split ricalcola +4 e +12 di entrambe le metà, merge quelli della regione
risultante, modifica dei confini quelli della sola regione cambiata; anche la
prima creazione inizializza valori calcolati dal PCM. I confini utente restano
esatti. Sotto 1320 frame: L=N, G=65536. Per regioni lunghe: ricerca di 264
candidati con bilanciamento di 88 frame per lato e pareggio all’ultimo candidato;
rapporto Q16 fra picco degli ultimi 264 frame e picco della coda. Silenzio
completo gestito con coefficiente unitario. Nessuna lettura oltre la regione,
nessuna modifica del PCM o della memoria audio. Regioni non coinvolte e byte
inutilizzati sono conservati. Una conferma degli stessi estremi non normalizza
metadati originali. Ricalcolo e riferimenti Pattern condividono il passo di
Annulla esistente.

Questa è una regola per l’editor a confini fissi derivata dalla ricerca,
**non** il produttore firmware completo: omette la ricerca che sposta la fine
e adatta la finestra del picco finale. Rimane l’interpretazione legacy di +8
come lunghezza. Nessuna integrazione dell’emulatore o modifica al renderer;
la coda hardware non è ancora simulata. Dettagli, formula e limiti in
[docs/slice-fields.md](docs/slice-fields.md#ricalcolo-nelleditor-con-confini-fissi).

Verifiche macOS: build Release; **5426 controlli in 14 suite CTest**, di cui
356 slice (36 nuovi). Prova factory: **1067 controlli**, 53 campioni slice / 638
regioni lette, modifiche del primo record di ciascun campione, split/merge,
riferimenti, serializzazione, tutti i 256 pattern preparati e salvataggio su
copia con riapertura, undo/redo oltre il salvataggio. **412 controlli nativi UI**
(50 slice, 160 Pattern, 57 Song, 85 blocchi, 20 Globali, 40 forma d’onda).
`tests/check_slices.py` ora calcola indipendentemente i metadati dei due record
divisi con somme dirette sul PCM e confronta l’intera copia UI: 27 byte cambiati,
nessuna modifica inattesa. Passati anche i sette verificatori binari preesistenti,
i test del dispositivo audio per Pattern/Song e l’avvio completo in locale C.
Tutte le 14 suite e la prova factory con salvataggio/riapertura (1067 controlli)
passano anche con AddressSanitizer/UndefinedBehaviorSanitizer.
Originale factory con SHA-256 invariato. Report e app nel `build/` del worktree.
Nessun ascolto soggettivo, nuova misura fisica o prova nelle VM.

## Anteprima emulata nella libreria interattiva — 14 dicembre 2026

Nuova decisione dell’utente: riprendere l’integrazione mantenendo l’editor di
libreria come prodotto centrale. Branch `feature/interactive-emulator`, base
`3d37a27` con ricalcolo slice e recupero dello spike `fe27fa3`. Nessuna modifica
in main o al worktree hardware `claude`.

Helper GPL separato in `emulator/bridge`; opzione `ESX_ENABLE_EMULATOR` e menu
Ascolto → Emulatore ESX-1. Sessione riusata fra Play/Stop e selezioni, sospesa
quando ferma. Modifiche non salvate e undo/redo ricaricati automaticamente dopo
250 ms; il firmware riparte dall’inizio se cambia il documento. Protocollo v2,
richieste numerate, coda coalescente, Stop anche in boot, copie temporanee limitate,
NVRAM privata e risorse liberate al cambio backend/documento o alla chiusura.
Campioni singoli e renderer C++ continuano a funzionare. Nessuna GUI emulatore
aggiunta all’editor e nessuna modifica al core upstream.

Verifica: build Release ON/OFF, 5426 controlli core/14 suite, 423 UI, 55 del
controller anche ASan/UBSan, 12 Rust, dispositivo reale con sessione riusata,
modifiche, fine/riavvio e cancellazione. App completa verificata via UI su
nome/BPM non salvati, aggiornamento e undo senza nuovo Play. Regressione audio
nativa e confronto binario slice passati; sorgente factory invariato. Limite
ASan della GUI con wx statico non strumentato riprodotto sullo spike precedente;
controlli Song passati escludendo soltanto le annotazioni dei contenitori.
Procedura e limiti precisi in [docs/emulator-integration.md](docs/emulator-integration.md).

Il successivo intervento di sincronizzazione senza boot è descritto sotto.
Restano posizione/playhead confermati dal firmware, seek e loop Song continuo;
nessuna nuova conferma fisica o prova nelle VM.


## Modifiche sincronizzate senza riavvio emulatore — 14 dicembre 2026

Sempre su `feature/interactive-emulator`, senza interventi su main/release o
sul worktree hardware. Protocollo v3 con `SYNC` distinto da Play. Nuovo adattatore
sul thread emulazione: aggiorna soltanto le differenze di RAM, pattern di lavoro
e NAND virtuale, attendendo prima il worker DSP. Mappe stock SD 01.03 e layout
PCM/slice verificati prima di scrivere; il riferimento avanza dopo conferma.

Step/Accent, note e gate si aggiornano senza Stop/Play. Nomi, parametri, FX/motion,
struttura Song, sample/slice e PCM richiedono riselezione e ripartenza del
trasporto: la macchina e il dispositivo audio restano avviati. Nessun patching
al core o alle istruzioni firmware; `prepare.py` genera una variante locale
dell’adattatore Rust a partire dai 54 file upstream verificati.

Verifica Release backend ON/OFF: 5426 controlli/14 suite CTest, 423 UI, 55
controller/processo anche ASan/UBSan e 15 Rust. Prova completa helper/dispositivo:
un processo, un boot per selezioni Pattern/Song, modifiche, undo/redo simulati,
PCM, import/delete, snapshot invalido rifiutato e richieste ravvicinate. Misura
DSP a 440/880 Hz conferma step, ripristino PCM e ottava Keyboard; contatori
continui per step/note/gate, ack circa 13–30 ms esclusi debounce/UI. Passati
anche audio nativo Pattern/Song, confronto binario slice e startup in locale C;
fixture originale invariata. Nessun ascolto soggettivo, prova ESX fisica o VM.
Limiti e riproduzione in [docs/emulator-integration.md](docs/emulator-integration.md).

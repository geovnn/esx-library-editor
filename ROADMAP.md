# Stato e prossimi passi

Aggiornato il 9 dicembre 2026.

## Collaudo hardware da fare

Il collaudo sulla ESX-1 è rimandato su richiesta dell'utente: non è disponibile ora e non blocca lo sviluppo.

- [ ] Caricare una copia della libreria di test 0.2 dopo aver salvato i dati presenti sullo strumento.
- [ ] Verificare che il campione 000 sia chiamato TEST-BD1, con suono e assegnazioni invariati.
- [ ] Verificare una libreria con un campione stereo reale: canali, durata, intonazione e ascolto.
- [ ] Verificare gli ESX generati dall’importazione WAV 0.3 e dalla sostituzione 0.4 sullo strumento, inclusi intonazione, loop/stretch/slice e pattern assegnati.

I confronti binari e i test audio eseguiti sul computer non costituiscono un collaudo hardware. Fino alla prova fisica, la compatibilità delle librerie modificate resta verificata soltanto tramite file e software.

## Sviluppo

- [x] 0.1: apertura ESX, ascolto ed esportazione WAV.
- [x] 0.2: rinomina, annulla/ripristina e salvataggio su copia verificata.
- [x] 0.3: motore di importazione WAV mono/stereo negli slot liberi, capacità e cronologia; verifiche automatiche completate.
- [x] 0.3: collaudo macOS di apertura, importazione stereo, riproduzione, annulla/ripristina, salvataggio, rilettura ed esportazione WAV.
- [x] Selettore macOS: pannelli AppKit asincroni, attivazione dell’app e finestra principale resa key; collaudo di «Vai alla cartella» superato anche dopo tre nuovi avvii.
- [x] 0.4: motore di sostituzione mono/mono e stereo/stereo, stesso slot e riferimenti, nome/livello conservati, reset marker dipendenti, memoria e cronologia; 51 nuovi controlli passati.
- [x] 0.4: verifica indipendente sul file reale di sostituzione mono e stereo, preservazione degli altri campioni e dei dati non audio, export e risalvataggio.
- [ ] 0.4: completare il collaudo dalla UI del confronto audio, Annulla, Sostituisci, annulla/ripristina e salvataggio/rilettura. Il codice e la build sono pronti; automazione interrotta da selettore nativo/sessione scaduta e quota di approvazione.
- [ ] Eliminazione dei campioni.
- [ ] Copia/spostamento con aggiornamento dei riferimenti nei pattern.
- [ ] Interpretazione dei valori Stretch step ancora sconosciuti.
- [ ] Build e collaudo Windows/Linux.
- [ ] Modifica di pattern, parti, effetti, motion sequence, song e impostazioni globali.

## Collaudo UI 0.3

Eseguito dopo l'autorizzazione dell'utente all'avvio e al controllo della build locale. I pannelli file macOS usano AppKit direttamente; Windows e Linux conservano wxFileDialog.

Aperta la libreria da 200 campioni, importato un WAV stereo a 48 kHz di 2 secondi nello slot 000S con nome DEMO-ST, avviata la riproduzione e verificati annulla/ripristina e stato modificato. La copia ESX salvata dalla UI è stata riaperta anche con il pulsante Apri: 201 campioni, 200 mono e 1 stereo. Il WAV esportato dalla copia riletta ha parametri e PCM identici al WAV di ingresso. Tutti i 200 campioni originali e i dati non audio sono preservati. Il collaudo UI non copre ancora Windows/Linux.

Il selettore macOS usa beginSheetModalForWindow con callback, senza runModal, cicli wx annidati o wxWindowDisabler (che su Cocoa crea un’altra sessione modale). Prima di presentare il pannello richiede l’attivazione dell’app e rende key la finestra principale: questo ha risolto lo stato Apri/Salva disabilitato riprodotto quando l’automazione invocava comandi nell’app avviata in background. I comandi da pulsanti/menu sono differiti; la chiusura e il cambio libreria attendono l’esito dell’eventuale salvataggio, compreso l’annullamento. I callback non sono invocati se la finestra proprietaria è stata distrutta.

Collaudo finale superato sulla stessa build dopo tre avvii: apertura di un nome accentato, percorso iCloud con spazi, riapertura della copia dal comando Apri da tastiera; «Vai alla cartella» con percorso completo o cartella e selezione da tastiera; annullamento di Apri; scelta WAV e annullamento dell’importazione. Verificati anche Salva prima di chiudere (Annulla mantiene la libreria modificata; Salva scrive la copia e chiude), riapertura del risultato ed esportazione WAV. La copia con TEST-SEL ha esattamente otto byte diversi, tutti nel nome dello slot 000; tutto l’audio e gli altri dati sono identici all’originale. Il WAV esportato dalla copia riletta coincide con l’audio originale. Il file iCloud fornito dall’utente è invariato. La segnalazione sul selettore è chiusa; il collaudo hardware e Windows/Linux restano da fare.

Sono passati 126 controlli automatici del motore. Il confronto indipendente sul file reale verifica tutti i 200 campioni preesistenti, importazione mono/stereo, PCM, padding, pattern, song, sezioni riservate, contatori e marker finali. Il file originale resta invariato.

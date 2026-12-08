# Stato e prossimi passi

Aggiornato l'8 dicembre 2026.

## Collaudo hardware da fare

Il collaudo sulla ESX-1 è rimandato su richiesta dell'utente: non è disponibile ora e non blocca lo sviluppo.

- [ ] Caricare una copia della libreria di test 0.2 dopo aver salvato i dati presenti sullo strumento.
- [ ] Verificare che il campione 000 sia chiamato TEST-BD1, con suono e assegnazioni invariati.
- [ ] Verificare una libreria con un campione stereo reale: canali, durata, intonazione e ascolto.
- [ ] Verificare gli ESX generati dall'importazione WAV 0.3 sullo strumento.

I confronti binari e i test audio eseguiti sul computer non costituiscono un collaudo hardware. Fino alla prova fisica, la compatibilità delle librerie modificate resta verificata soltanto tramite file e software.

## Sviluppo

- [x] 0.1: apertura ESX, ascolto ed esportazione WAV.
- [x] 0.2: rinomina, annulla/ripristina e salvataggio su copia verificata.
- [x] 0.3: motore di importazione WAV mono/stereo negli slot liberi, capacità e cronologia; verifiche automatiche completate.
- [ ] 0.3: completare il collaudo dell'interfaccia di importazione, ascolto, annulla/ripristina e salvataggio/rilettura.
- [ ] Sostituzione ed eliminazione dei campioni.
- [ ] Copia/spostamento con aggiornamento dei riferimenti nei pattern.
- [ ] Interpretazione dei valori Stretch step ancora sconosciuti.
- [ ] Build e collaudo Windows/Linux.
- [ ] Modifica di pattern, parti, effetti, motion sequence, song e impostazioni globali.

## Collaudo UI 0.3 da completare

La UI è implementata e la build macOS è compilata. La revisione automatica dell'ambiente ha bloccato l'accesso all'app compilata localmente, richiedendo una conferma esplicita al momento dell'avvio. Riprendere il collaudo dalla finestra dopo questa autorizzazione; non considerarlo già superato.

Sono passati 126 controlli automatici del motore. Il confronto indipendente sul file reale verifica tutti i 200 campioni preesistenti, importazione mono/stereo, PCM, padding, pattern, song, sezioni riservate, contatori e marker finali. Il file originale resta invariato.

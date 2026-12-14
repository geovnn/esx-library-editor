# Verifica locale — 14 dicembre 2026

Host Apple M2, macOS 27.0.1 arm64, Clang 21, Rust 1.99.1; build release.
NewTribe-SX fissato a `7034dd34115604fee83b7f529910aac5fffccfb6`.

- Compilati il bridge Rust e l'app con `ESX_ENABLE_EMULATOR_SPIKE=ON`.
- Compilata anche l'app con l'opzione OFF, senza dipendenze Rust nel processo editor.
- CTest: **14/14** suite core superate.
- Pannelli nativi: **164** controlli Pattern e **60** Song, inclusi caricamento,
  stato esterno senza cursore e fine del playback.
- Processo esterno: **33** controlli superati, anche sotto AddressSanitizer
  (`detect_leaks=0`); nessun errore di memoria rilevato.
- Frontend audio Rust upstream: **10/10** test superati (DC, prime/fade,
  ricampionamento, velocità, tube/master, underrun e buffer).
- Regressione su dispositivo dei player nativi Pattern e Song superata.
- Bridge reale: **8 scenari** superati a volume master 0,03, con callback del
  dispositivo attiva e segnale frontend non nullo nei casi sintetici. Pattern
  A.01/B.01/D.64, Song 01/02, arresto manuale e automatico, Loop Song e
  cancellazione durante l'avvio. Dati in [validation-device.json](validation-device.json).
- Nessun underrun nei singoli scenari brevi, salvo **uno al riavvio del Loop Song**:
  tale riavvio interrompe e riapre il flusso verso il buffer, quindi non è continuo.
  Queste prove non certificano la stabilità durante sessioni lunghe.

Verifica manuale dell'editor tramite interfaccia nativa:

1. Apertura della copia controllata `dry.esx` e selezione del backend emulato.
2. Play mostra caricamento, poi “Emulatore in ascolto”; tooltip firmware `dry | A.01`.
3. Modifica del nome in `SPIKE`: riproduzione fermata, pulsante ripristinato.
4. Nuovo Play: il display del firmware riporta `SPIKE | A.01`, senza salvataggio.
5. Stop, ritorno al renderer integrato e ripristino del nome tramite Undo.
6. Chiusura della finestra; nessun processo helper o directory temporanea di
   playback rimasti al termine delle verifiche.

La libreria factory originale conserva lo SHA256
`754d7cc0cbe88becdaa8f3d5c353f20b104d0d525167bd43d781a0e8dd20a445`.
Anche `dry.esx` conserva il suo hash originale. Main è rimasto a `5700e89`, pulito;
il worktree dell'altro agente non è stato modificato.

I test verificano integrazione, trasporto e percorso audio. Non verificano la
fedeltà del DSP rispetto a una ESX fisica, la precisione del bordo finale di un
pattern senza Loop o la riproduzione continua al riavvio di una Song.

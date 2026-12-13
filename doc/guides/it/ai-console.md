# Console IA

Scegli **IA** nella barra principale o digita `ai` nella console (Ctrl+Shift+C). Con **Invio** invii il messaggio, con **Maiusc+Invio** vai a capo. Controlla prima il testo e i riferimenti. Il fornitore riceve il testo e i dati della selezione. L’audio resta sul computer. La scrittura è limitata alla cartella di lavoro e alle sue sottocartelle. I cataloghi sono protetti.

## Collegamento e autorizzazioni

Nelle impostazioni IA scegli Codex e la modalità di autorizzazione. Connettiti e verifica il collegamento. Per impostazione predefinita devi confermare ogni modifica.

## Dettatura

Configura il programma locale `whisper-cli` e il modello. Avvia e arresta la dettatura, poi correggi la trascrizione prima di inviarla. La registrazione si interrompe dopo 90 secondi.

## Riferimenti geometrici

In una parte o in un assieme scegli l’opzione per indicare un elemento in 3D. Scorri i candidati con il pulsante destro e conferma con il sinistro. Puoi aggiungere fino a 16 riferimenti.

## Client MCP esterno

Configura l’assistente esterno per avviare il programma locale `zima-cad-cli` con `--mcp`. Il programma usa un ambiente di lavoro separato. Per esaminare una parte aggiungi `--mcp-document` seguito dal percorso del file. Abilita la scrittura solo per progetti attendibili con `--mcp-write` e `--working-directory` seguito dal percorso del progetto. Le modifiche vengono quindi eseguite senza conferme individuali. I cataloghi restano protetti.

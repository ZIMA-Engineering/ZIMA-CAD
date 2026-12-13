# Raccordo e smusso

## Prima di iniziare

Attiva un corpo modificabile con un solido già calcolato. I comandi utilizzano gli spigoli presenti nel punto della cronologia in cui si inserisce la funzione.

## Procedura

1. Scegli **Raccordo** o **Smusso**. Per creare e modificare la funzione si usa la stessa finestra delle proprietà.
2. Fai clic sugli spigoli per aggiungerli o rimuoverli. Controlla l’elenco della selezione.
3. Per il raccordo scegli un raggio costante R o variabile R1 → R2 e verifica il verso. Per lo smusso scegli A × A, A × B o A + angolo. Se i valori sono asimmetrici controlla il lato di riferimento.
4. Scegli **ZIMA** o **OCCT** e verifica i segmenti tangenti raccolti automaticamente. Rimuovendo una riga escludi solo quel segmento. Se il calcolo ZIMA fallisce, il programma non passa automaticamente a OCCT.
5. Conferma con **OK** per calcolare oppure scegli **Annulla** per scartare la modifica.

## Verifica

Controlla gli spigoli interessati e il lato. Riapri le proprietà per vedere gli spigoli originali e correggere i riferimenti. Un doppio clic sul raccordo mostra le quote dei parametri.

Se il primo **OK** segnala un errore, la finestra rimane aperta. Un secondo **OK** senza modifiche può salvare una definizione strutturalmente valida come irrisolta. La geometria resta da correggere nelle proprietà.

Consulta [Raccordo e smusso](../../USER_MANUAL.md#fillet-and-chamfer) e le [regole dei parametri](../../EDGE_TREATMENT_COMMANDS.md).

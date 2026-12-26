# Gestione file

Nell’elenco dei file fai clic con il pulsante destro su una parte `.prtz` e scegli **Apri**. Puoi anche fare doppio clic sul nome. Se la parte è già aperta, ZIMA-CAD attiva la sua scheda e conserva le modifiche non salvate.

## Cartella di lavoro

La casetta riporta alla cartella iniziale. L’icona della cartella con la freccia imposta la cartella visualizzata come cartella di lavoro.

## Selezionare una cartella

Fai clic su P-102 per visualizzarne il contenuto. L’ultima icona dell’intestazione ripristina la vista completa dell’origine e seleziona la cartella di lavoro.

## Cataloghi

Fai clic sull’intestazione sotto l’albero per espandere o comprimere l’elenco.

## Librerie dei produttori

**Aggiungi dal catalogo…** installa tutte le cartelle ITEM o HIWIN con modelli, anteprime e collegamenti. **Aggiorna questa cartella…** sostituisce le parti del catalogo per cui esiste una nuova versione senza salvare le modifiche locali agli originali. Salva le varianti con un altro nome. I file aggiunti rimangono in locale.

## Rinominare insieme i file collegati

Selezionare almeno due file (.prtz, .asmz, .drwz o .toolz) nella stessa cartella. Scegliere **Rinomina in gruppo…** nella barra inferiore o nel menu contestuale di una riga selezionata. Scegliere una cartella superiore che contenga gli assiemi e i disegni collegati. I documenti chiusi esterni a questa cartella sono esclusi dalla ricerca.

In `ZE0026-0100-0001` selezionare `01` nelle posizioni 8 e 9 e sostituirlo con `02`. I suffissi `0001` e `0002` rimangono invariati. Per una sequenza indicare il primo numero e il passo. Verificare l’anteprima e i disegni omonimi, lasciare attivo il backup, scegliere **Verifica collegamenti** e confermare con **OK**.

## Ripristinare una cartella dal backup

Fai clic con il pulsante destro sulla cartella e scegli **Cronologia versioni…**. Seleziona la data del backup, quindi un file, una sottocartella o tutta la cartella. Verifica la destinazione e le modifiche. **OK** crea gli elementi mancanti e sovrascrive i file elencati. Gli altri file restano invariati. Chiudi prima i documenti interessati. Per conservare lo stato attuale, usa **Esegui backup della cartella…** prima del ripristino.

## Backup delle sorgenti personali tramite SFTP

Nelle impostazioni globali apri i backup. Scegli **SFTP · Copia dei file**, una cartella di destinazione e sorgenti con nomi di cartella diversi. Verifica prima il server nel file SSH known_hosts. Il backup usa il file di chiave o l’agente SSH. Se l’accesso fallisce, immetti la password del server per questa esecuzione. Ogni sorgente ha una propria cartella leggibile. ZC confronta dimensioni e data di modifica, salta i link simbolici e conserva sul server i file eliminati in locale. I file sostituiti non hanno cronologia.

## Convertire disegni in PDF

Scegli **PS2PDF** dal menu della cartella. ZIMA-CAD elenca i file PS, EPS e PLT che contengono PostScript. È necessario Ghostscript. Seleziona la destinazione e i file sorgente.

Se il PDF esiste già, la riga è disattivata. Seleziona **Sovrascrivi i PDF esistenti per i file selezionati**, controlla gli avvisi e premi **OK**. Seleziona una sola sorgente per PDF. Cambiando cartella dovrai autorizzare di nuovo la sovrascrittura. In caso di errore di conversione il PDF precedente rimane intatto.

![Convertire disegni in PDF](../images/it/ps2pdf.png)

## Provare il PDM

Usa solo dati di esempio nella scheda **PDM**. L’anteprima è locale. Chiunque usi il computer può scegliere una delle quattro identità simulate.

Come Eva, assegna il lavoro a Jan e specifica cartella e intervallo di numeri. Passa al profilo di Jan e rispondi nella scheda di lavoro. Dopo la consegna, commenta la versione specifica. Filtra il lavoro per assegnatario e stato.

![Provare il PDM](../images/it/pdm.png)

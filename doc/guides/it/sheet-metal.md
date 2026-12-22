# Lamiera

## Prima di iniziare

Attiva un corpo modificabile di una parte e scegli **Lamiera** tra le aree di lavoro. Per questa procedura serve un modello di lamiera già calcolato, con tratti piani e pieghe definiti.

## Procedura

1. Apri **Proprietà lamiera…** e verifica lo spessore del materiale e il fattore K della parte. Conferma le impostazioni.
2. Esamina il modello piegato. Prima di svilupparlo controlla il verso delle pieghe e il lato del materiale.
3. Scegli **Spiega**. Mantieni tutte le regioni compatibili oppure attiva **Seleziona singole funzioni** e scegli le regioni nell’albero o nella vista.
4. Conferma con **OK** e controlla la geometria sviluppata. Salva la parte ed esporta lo sviluppo con il comando **DXF** della barra degli strumenti Lamiera.
5. Usa **Ripiega** se le operazioni successive richiedono di nuovo lo stato piegato.

## Verifiche

Sullo spigolo scegli **Prima estremità**, **Punto medio dello spigolo** o **Seconda
estremità**. La posizione attiva appare in ciano. Il collegamento allo spigolo blocca il
piano dello schizzo, la direzione di rotazione e lo scambio dei lati della lamiera di
rivoluzione. Per una linguetta di transizione seleziona lo spigolo circolare.
L’estremità scelta rimane allineata al variare della larghezza. Lo scostamento viene
salvato rispetto al punto medio dell’arco. Verificalo dopo una modifica dell’arco
originale.

Per un taglio della lamiera di uguale profondità su entrambi i lati seleziona
**Simmetrico**. Deselezionalo per impostare **Lato 1** e **Lato 2** separatamente.
Disattiva il taglio sul secondo lato per un taglio unilaterale.

**Spiega** e **Ripiega** aggiungono operazioni alla cronologia. Le definizioni precedenti restano disponibili. Riapri **Proprietà** per modificarle oppure usa i comandi per annullare e ripetere le operazioni confermate.

Verifica le dimensioni dello sviluppo in base al processo produttivo. Il fattore K predefinito richiede una taratura specifica per il materiale. **Lamiera da corpo** riconosce le superfici piane e cilindriche tangenti supportate. Non consente la conversione di forme libere arbitrarie.

Vedi [Lamiera](../../SHEET_METAL.md), [Stati della lamiera](../../SHEET_STATE_DEVELOPMENT.md) e [Conversione e DXF](../../SHEET_EXCHANGE.md).

## Varianti sviluppate per i disegni

Nell’albero fai clic con il pulsante destro su un’operazione **Spiega** e scegli **Crea variante sviluppata…**. Si apre la normale tabella di famiglia con una nuova riga e l’operazione selezionata attiva. Controlla il nome e conferma con **OK**. **Annulla** scarta la bozza. Le righe esistenti rimangono invariate. Se il nome è già in uso, il programma propone un suffisso numerico.

In **Impostazioni globali → Lamiera** imposta **Suffisso del nome della variante sviluppata**. Con il valore predefinito `_flat`, da `bracket.prtz` si ottiene `bracket_flat`. La configurazione del progetto ha la precedenza sul suffisso globale. Puoi scegliere la variante come origine di un disegno con la normale procedura per le famiglie.

**Spiega** può trovarsi anche a metà della cronologia. Le operazioni successive mantengono le proprie definizioni e i propri stati di soppressione. Un’operazione **Ripiega** successiva può ripiegare il risultato. Le dipendenze interrotte restano errori di calcolo da correggere.

![Nome della variante sviluppata nelle impostazioni globali](../images/it/sheet-flat-settings.png)

## Tabelle di piegatura facoltative

In **Impostazioni globali → Lamiera** apri l’editor delle tabelle di piegatura. Seleziona o aggiungi un gruppo tecnologico di materiali, aggiungi gli spessori e inserisci gli utensili verificati in officina. I gruppi sono indipendenti dal materiale fisico della parte. Ogni riga contiene il nome della matrice, l’apertura a V, il raggio interno Ri, il fattore K e l’intervallo di angoli ammesso. Puoi indicare anche produttore, punzone e note. Il raggio esterno è pari a Ri + spessore della lamiera. La sola matrice non determina un valore universale di K. I gruppi forniti non contengono tarature fittizie degli utensili.

Scegli un utensile predefinito per ogni combinazione di gruppo e spessore. Attiva le tabelle e scegli un gruppo nelle impostazioni globali per inizializzare le nuove parti. **Proprietà lamiera…** imposta il valore predefinito della parte. Nelle proprietà di ciascuna piega o piega lungo una linea puoi scegliere un altro utensile compatibile. **Valori manuali** consente di modificare i valori correnti. Per **Lamiera da corpo** sono disponibili solo gli utensili compatibili con il raggio di origine. La scelta modifica K e la nota di lavorazione, mantenendo il raggio.

Nell’editor **OK** salva il catalogo e **Annulla** scarta la bozza. La parte memorizza anche i dati dell’utensile assegnato. Le modifiche successive al catalogo lasciano invariati i modelli esistenti. Nel disegno, nella sezione dei simboli del comando per mostrare o nascondere le quote, puoi visualizzare angolo di piega, Ri, matrice e apertura a V anche su una variante sviluppata. La tabella non calcola la capacità della pressa, il ritorno elastico o le collisioni della macchina.

![Editor delle tabelle di piegatura con dati di officina di esempio](../images/it/bending-tools.png)

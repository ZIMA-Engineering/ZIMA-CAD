# Estrusione, rivoluzione e pareti sottili

## Prima di iniziare

Attiva un corpo modificabile in una parte. Puoi creare funzioni che aggiungono materiale anche in una parte attivata all’interno di un assieme.

## Procedura

1. Scegli **Estrusione** o **Rivoluzione**. Nelle proprietà imposta i riferimenti di posizionamento, il piano di base e l’eventuale scostamento dal piano.
2. Apri **Schizzo** e traccia il profilo. Per una rivoluzione crea un asse di costruzione verde. ZIMA-CAD conserva l’asse selezionato. In assenza di una scelta usa il primo asse idoneo.
3. Termina lo schizzo. Imposta la lunghezza di estrusione o l’angolo di rivoluzione e verifica la direzione nell’anteprima.
4. Scegli **Aggiungi** o **Sottrai**. Per una parete sottile indica lo spessore e scegli il lato o la distribuzione simmetrica.
5. **OK** calcola e conferma la funzione. **Annulla** scarta la definizione in corso.

## Verifica

Un profilo chiuso può generare un solido. Per un profilo aperto scegli una parete sottile o una superficie, se prevista dal comando. La modalità **Fino a…** richiede un riferimento raggiungibile. Per la sottrazione puoi attraversare tutto il corpo. Controlla su quale lato si trova il materiale.

Quando riapri le **Proprietà**, la vista mostra temporaneamente la geometria precedente alla funzione. Un clic seleziona la funzione. Un doppio clic mostra le quote dei parametri.

Consulta [Estrusione, rivoluzione e pareti sottili](../../USER_MANUAL.md#extrusion-revolution-and-thin).

## Lunghezza del grezzo e dimensioni parte

Nelle relazioni della parte digita `L = ` e scegli **Dimensioni parte** e **Lunghezza del grezzo inclusi i tagli obliqui**. Per un margine di 5 mm in un modello in millimetri, usa `L = model.stock_length + 5`. Se `L` è già definita, modifica la riga esistente. Premi **OK** e rigenera.

Per i profilati diritti si misura il solido finito nella direzione di estrusione, inclusi i tagli obliqui. Per un arco circolare si usa la linea mediana del profilato tra gli angoli estremi dei tagli. Un quarto di cerchio di raggio 1 000 mm senza tagli obliqui si sviluppa per 1 570,796 mm. Aggiungi a parte la correzione di curvatura.

`model.box_x`, `model.box_y` e `model.box_z` indicano l’ingombro lungo gli assi della parte. Per più corpi non è disponibile una lunghezza comune del grezzo.

![Lunghezza del grezzo e dimensioni parte](../images/it/length.png)

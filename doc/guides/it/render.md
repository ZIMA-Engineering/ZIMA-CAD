# Rendering

## Prima di iniziare

Calcola i corpi solidi di una parte oppure apri un assieme con componenti già calcolati. Imposta colori e aspetto, poi scegli l’inquadratura iniziale.

## Procedura

1. Attiva la radice della parte o l’assieme interessato e scegli **Crea rendering**.
2. Mantieni **Corpi visibili** o usa **Corpi selezionati** per indicare le origini. Per un assieme scegli **Componenti visibili** o **Componenti selezionati**. Imposta le dimensioni dell’immagine e la qualità del campionamento, poi conferma con **OK**.
3. Aggiungi o modifica le camere e le luci. Nelle **Proprietà del rendering** indica la camera attiva.
4. Scegli **Renderizza immagine**. La scheda **Rendering** mostra l’avanzamento e il risultato. **Galleria dei rendering** riapre la scheda.
5. Esporta l’immagine in PNG o JPEG. Per conservare una copia nel documento nativo scegli **Salva nella parte** o **Salva nell’assieme**. Salva il documento per memorizzare la galleria nel file `.prtz` o `.asmz`.

I campi di selezione consentono di scegliere le origini dall’albero o dalla vista, sostituirle, esaminarle separatamente con l’icona a forma di occhio o rimuoverle. I componenti ripetuti e annidati conservano posizioni, colori e texture individuali. Il rendering lascia invariate le posizioni di costruzione.

![Proprietà del rendering di un assieme](../images/dialogs/it/assembly-render.png)

Nelle parti e negli assiemi i simboli delle telecamere e delle luci mantengono le stesse dimensioni sullo schermo durante lo zoom. Il contorno diventa azzurro al passaggio del puntatore o alla selezione.

## Verifiche

Il rendering utilizza una copia della geometria già calcolata. Le modifiche successive al modello lasciano intatte le immagini precedenti. Chiudendo la scheda **Rendering** il calcolo prosegue. Per arrestarlo scegli **Interrompi rendering** o chiudi il documento di origine.

Aumentando i campioni puoi ridurre il rumore. Le immagini conservate documentano gli stati precedenti e aumentano le dimensioni del file. L’animazione e la rifrazione nel vetro sono escluse. Per la disponibilità delle scene di assieme consulta il resoconto di verifica indicato nella documentazione.

Vedi [Rendering](../../RENDER.md).

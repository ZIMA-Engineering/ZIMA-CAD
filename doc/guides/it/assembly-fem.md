# Analisi FEM dell’assieme

Avvia **FEM volumetrico** in un assieme. Conferma le sorgenti e i collegamenti, poi assegna i vincoli e i carichi ai corpi interessati. Genera la mesh con elementi T4 o T10 ed esegui un’analisi statica lineare. Dopo aver modificato una sorgente, rigenera esplicitamente l’assieme e ripeti il calcolo.

## Ambito della selezione

Per la prossima selezione scegli un’intera occorrenza della parte oppure un singolo corpo risultante. Indica l’occorrenza desiderata nell’albero o nella vista.

## Sorgenti e materiale

Esamina ogni riga con l’icona dell’occhio. Una parte intera comprende anche i corpi risultanti nascosti, purché non siano sospesi. I corpi utilizzati da un’operazione booleana contribuiscono solo attraverso il risultato. Il materiale è quello della parte.

## Trasferimento del carico

Aggiungi un collegamento solidale e seleziona due corpi che condividono una superficie. Il solo posizionamento o il contatto lungo uno spigolo non bastano a trasferire il carico.

## Struttura reticolare spaziale da schizzi

Nel gruppo **FEM** scegliere **FEM ad aste**. Selezionare le occorrenze delle parti nella vista 3D. Passare a Corpo o Schizzo e fare clic su una linea per affinare la selezione. Confermare con **OK**. Assegnare vincoli e carichi direttamente ai nodi creati. ZC usa le loro posizioni nell’assieme. Scegliere se collegare le aste che si intersecano. Un incrocio nella sola proiezione non crea un nodo. Confermare e salvare l’assieme. Vedere [l’esempio del ponte](fem.md#warren).

Per flessione e torsione attiva **Telaio 3D con nodi rigidi**. Inserisci i [momenti nodali](fem.md#frame) negli assi globali dell’assieme.

## Saldatura a rulli

In uno schizzo dell’assieme sul piano di contatto tracciare un percorso continuo senza diramazioni con segmenti e archi di cerchio. Scegliere **Saldatura…**, **Saldatura 3D** e **Saldatura a rulli**. Selezionare le due facce delle lamiere a contatto e lo schizzo in **Percorso del cordone**.

Immettere la larghezza totale. Per 4 mm lasciare 2 mm su ogni lato e intorno alle estremità. La fascia deve rimanere su entrambe le lamiere ed evitare i fori. Confermare con **OK**. Includere entrambe le lamiere e la saldatura in **FEM volumetrico**. Solo la fascia trasferisce il carico, senza massa aggiuntiva. Dopo una modifica dello schizzo rigenerare l’assieme e ricreare la mesh.

![Saldatura a rulli](../images/it/seam.png)

## Estremità di un cordone continuo

Seleziona le due facce del giunto. In una serie di assieme puoi scegliere una copia specifica della parte. Per un cordone rettilineo mantieni attivo **Intera lunghezza** e seleziona **Limiti del cordone**. Fai clic nel campo iniziale o finale e scegli una faccia, uno spigolo rettilineo o un vertice. Un campo vuoto mantiene l’estremità originale.

Il piano taglia il cordone secondo la propria inclinazione. Disattiva il taglio sulla faccia per ottenere un taglio perpendicolare a quella estremità. Il vertice viene proiettato sull’asse del cordone. Per uno spigolo rettilineo si usa il punto più vicino all’asse. Se lo spigolo è parallelo scegli un vertice.

Usa **Aggiungi tratto** per includere il lato opposto della nervatura. Per un doppio smusso mantieni la stessa faccia piana di testa e scegli lo smusso opposto. Rigenera dopo lo spostamento della parte. Solo le facce del giunto trasferiscono il carico.

![Estremità di un cordone continuo](../images/it/weld-limits.png)

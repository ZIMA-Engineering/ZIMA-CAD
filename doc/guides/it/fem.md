# FEM

## Prima di iniziare

Calcola un corpo solido nella parte e assegna al materiale le proprietà appropriate. Scegli un’analisi compatibile con il modello fisico da studiare.

## Procedura

1. Disattiva il corpo attivo per tornare alla radice della parte. Scegli **FEM volumetrico**. Nelle **Proprietà del corpo FEM** seleziona il corpo di origine e il tipo di analisi. Conferma con **OK**.
2. Definisci le condizioni al contorno. Per l’analisi meccanica specifica vincoli, forze o pressioni. Per la conduzione del calore imposta le condizioni termiche supportate.
3. Genera esplicitamente la mesh volumetrica e controlla la diagnostica prima di avviare il solutore.
4. Avvia il calcolo dal pannello FEM scegliendo **Statica lineare**, **Analisi termica stazionaria** o **Analisi termomeccanica**.
5. Seleziona i risultati di spostamento, tensione o temperatura. Esamina i valori estremi e i punti di misura inseriti. Raffina la mesh e confronta i risultati.

## Verifiche

L’analisi meccanica è un’analisi statica elastica lineare per materiali isotropi e piccoli spostamenti. L’analisi termica è stazionaria. La dilatazione termica opzionale utilizza un accoppiamento unidirezionale per piccole deformazioni. La modalità combinata tiene conto anche di forze e pressioni.

L’amplificazione della deformazione modifica solo la visualizzazione. Lo spostamento calcolato rimane invariato. L’animazione illustra un caso statico. Sono esclusi il calcolo dinamico, il contatto, la plasticità, il riscaldamento transitorio e le proprietà dipendenti dalla temperatura.

Modifica le definizioni in **Proprietà** e ricalcola quando cambiano i dati. Il salvataggio in formato nativo conserva le definizioni FEM supportate e i riferimenti di misura. La corretta esecuzione della generazione della mesh e del calcolo, da sola, non dimostra l’accuratezza ingegneristica dei risultati.

Vedi [Funzionalità e limiti del FEM](../../FEM_STATUS.md).

[FEM di assieme](assembly-fem.md)

<a id="warren"></a>

## Un ponte reticolare da due schizzi

Aprire [Warren-12m.prtz](../../../examples/fem/Warren-12m.prtz). Fare clic con il pulsante destro sul gruppo **FEM** nell’albero e scegliere **FEM ad aste**. Gli schizzi dei correnti e delle diagonali sono già selezionati. Fare clic su **Calcola**.

![Ponte Warren nella vista 3D con vincoli, carichi e forze assiali](../images/it/wire-fem.png)

**Modifica nelle tabelle…** mostra tutti i nodi e le aste. Ripetere il calcolo nella finestra per visualizzare i risultati nelle tabelle.

![Ponte Warren calcolato con due appoggi e cinque carichi](../images/it/warren-truss.png)

La vista XY mostra 13 nodi e 23 aste. Cinque carichi di 10 kN agiscono verso il basso. Scorrere la tabella dei nodi verso destra fino a Ry. Ogni appoggio ha una reazione di 25 000 N. Le aste blu sono tese e quelle arancioni compresse.

Nella vista 3D fare clic su una linea per selezionare l’intero schizzo. Passare a Corpo per scegliere tutti gli schizzi di un corpo. Confermare con **OK**. Scegliere **Vincolo nodale** o **Forza** e fare clic su un nodo. Per **Sezione asta** fare clic su un’asta. Per applicare un momento, attivare **Telaio 3D con nodi rigidi** alla creazione dello studio.

Inserire i vincoli, le forze in N, E in MPa e l’area A in mm². Per un reticolo nel piano XY bloccare Z in tutti i nodi. In 3D usare i vincoli effettivi. Le aste incernierate trasmettono solo sforzi assiali. Confermare con **OK** e salvare il documento per conservare i dati e la visibilità dei simboli. Ripetere il calcolo alla riapertura.

<a id="frame"></a>

## Applicare un momento a un nodo

**Modifica nelle tabelle…** — In una copia del ponte attiva **Telaio 3D con nodi rigidi**. Tutti i nodi diventano rigidi. In **Momenti nodali** blocca θx, θy e θz al nodo 1. Al nodo 3 inserisci `100000` in Mz per applicare 100 N·m attorno all’asse Z globale. Il segno negativo inverte il verso. Mx, My e Mz sono in N·mm.

![Momento al nodo 3 e rotazioni bloccate al nodo 1](../images/it/frame-moments.png)

Controlla E e A in **Aste e forze**. In **Sezioni e momenti alle estremità** inserisci G, Iy, Iz, la costante torsionale J e la rotazione della sezione. I valori iniziali presuppongono una sezione quadrata piena e ν = 0,3. Se cambi A in seguito, questi valori restano invariati.

Fai clic su **Calcola telaio**. A destra nella tabella trovi le rotazioni θ in radianti e i momenti di reazione RM negli assi globali. M1 e M2 usano gli assi locali dell’asta. Conferma con **OK** e salva la parte o l’assieme. Ripeti il calcolo alla riapertura.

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

Aprire [Warren-12m.prtz](../../../examples/fem/Warren-12m.prtz). Nell’albero sotto **FEM** fare doppio clic su **Reticolare 1** e scegliere **Calcola**.

**Nuova FEM ad aste** aggiunge uno studio indipendente. Nella vista o nell’albero un clic seleziona un elemento e un doppio clic ne apre le impostazioni. Modificare il giunto sul nodo e il vincolo, la forza o il momento sul simbolo. Le aste dritte hanno inizialmente giunti a cerniera. Il doppio clic sul contorno del profilo modifica solo l’asta selezionata.

![Ponte Warren nella vista 3D con vincoli, carichi e forze assiali](../images/it/wire-fem.png)

Fate clic su un’asta per leggere la forza assiale e la tensione assiale media σ = N/A. Il segno + indica trazione, − compressione e 0 una forza assiale trascurabile. Fate clic su un nodo per leggere lo spostamento e la reazione.

Il ponte ha 13 nodi e 23 aste. Cinque carichi da 10 kN agiscono verso il basso. Verificate sui nodi 1 e 13 che ciascuna reazione verticale sia di 25 kN. La tensione assiale esclude la flessione.

Confrontate le due forme con **Mostra deformazione** e **Forma originale**. In **Animazione della deformazione** impostate il fattore 1 per vedere gli spostamenti reali. L’animazione interpola il risultato statico. Le forze corrispondono al carico completo.

Nella vista 3D fare clic su una linea per selezionare l’intero schizzo. Passare a Corpo per scegliere tutti gli schizzi di un corpo. Confermare con **OK**. Scegliere **Vincolo nodale** o **Forza** e fare clic su un nodo. Per **Sezione asta** fare clic su un’asta. Per applicare un momento, attivare **Telaio 3D con nodi rigidi** alla creazione dello studio.

In **Vincolo nodale** scegliete **Cerniera fissa** per il nodo 1. Per il nodo 13 scegliete **Carrello** e impostate **Direzione di scorrimento** su X. Lo spostamento in X e le rotazioni restano liberi. Gli spostamenti in Y e Z sono bloccati. Per le altre combinazioni scegliete **Vincoli personalizzati**.

![Carrello al nodo 13 con scorrimento libero lungo X](../images/it/warren-truss.png)

Inserire i vincoli, le forze in N, E in MPa e l’area A in mm². Per un reticolo nel piano XY bloccare Z in tutti i nodi. In 3D usare i vincoli effettivi. Le aste incernierate trasmettono solo sforzi assiali. Confermare con **OK** e salvare il documento per conservare i dati e la visibilità dei simboli. Ripetere il calcolo alla riapertura.

### Assegnare una sezione dalla libreria

Nella parte o nell’assieme scegli **Assegna sezione**. Seleziona più aste nella vista 3D. Fai di nuovo clic per deselezionare un’asta. Con **Scegli profilo…** apri una parte dalle tabelle tecniche. ZIMA-CAD legge il primo schizzo del primo corpo. Usa una singola regione chiusa composta da segmenti, archi o cerchi. Sono ammessi i fori.

I contorni turchesi si trovano a metà delle aste con il baricentro sull’asse. Immetti l’angolo o usa ±90°. Per un telaio inserisci la costante torsionale J in mm⁴ dalla tabella dei profili. L’area e i momenti principali d’inerzia provengono dallo schizzo. E e G restano invariati. **OK** salva contorni e angoli nello studio. Fai doppio clic sul contorno per ruotarlo. **Mostra sezioni** controlla la visibilità. La modifica manuale dell’area o dei momenti d’inerzia scollega il profilo.

### Aste curve

Selezionare un arco di cerchio nello schizzo. ZIMA-CAD attiva il telaio 3D con nodi rigidi e divide l’arco in brevi elementi rettilinei per il calcolo. Ogni tratto tra due nodi di collegamento resta selezionabile come una sola asta. La sezione segue la tangente. Regolarne la rotazione a metà arco. Dopo il calcolo, fare clic sull’arco per leggere N e N/A nel punto medio. Questi valori possono variare lungo l’arco ed escludono la tensione di flessione. Usare questa approssimazione per aste snelle con raggio di curvatura grande rispetto all’altezza della sezione.

<a id="frame"></a>

## Applicare un momento a un nodo

Su una copia del ponte aprite **Impostazioni dello studio…** e attivate **Telaio 3D con nodi rigidi**. Mantenete gli schizzi selezionati. Azzerando lo studio si perdono carichi, vincoli e sezioni. Al nodo 1 scegliete **Incastro**. Scegliete **Momento**, fate clic sul nodo 3 e inserite 100000 in Mz per applicare 100 N·m attorno all’asse Z globale. Il segno negativo inverte il verso.

![Momento al nodo 3 e rotazioni bloccate al nodo 1](../images/it/frame-moments.png)

In **Sezione asta** verificate E, A, G, Iy, Iz, la costante torsionale J e l’angolo della sezione. I valori iniziali presuppongono una sezione quadrata piena e ν = 0,3. La modifica di A lascia invariati gli altri valori.

Scegliete **Calcola**. Fate clic su un nodo per leggere le rotazioni θ in radianti e i momenti di reazione RM negli assi globali. Un clic su un’asta mostra i momenti alle estremità M1 e M2 negli assi locali. Salvate la parte o l’assieme per conservare i dati.

# FEM

## Prima di iniziare

Calcola un corpo solido nella parte e assegna al materiale le proprietà appropriate. Scegli un’analisi compatibile con il modello fisico da studiare.

## Procedura

1. Disattiva il corpo attivo per tornare alla radice della parte. Scegli **Crea analisi FEM**. Nelle **Proprietà del corpo FEM** seleziona il corpo di origine e il tipo di analisi. Conferma con **OK**.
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

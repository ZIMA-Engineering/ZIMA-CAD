# Assieme

## Prima di iniziare

Prepara le parti o i sottoassiemi in formato nativo e crea un assieme (`.asmz`). Ogni occorrenza inserita ha un’identità e un posizionamento propri.

Attiva il nome del file per gli strumenti del documento o **Assieme** per modellare. Fai doppio clic su un ramo o scegli **Attiva** nel menu contestuale. **Simulazioni** raggruppa **Meccanismi**, FEM, CFD e **Analisi**.

Per controllare un gomito, esponi gli angoli TURN della parte e BEND del sottoassieme nelle relazioni tramite **Ingressi dei componenti**. Collega BEND a TURN e ANGLE dell’assieme principale a BEND. Porta ANGLE da 90° a 45° e scegli **Rigenera**. Controlla le sorgenti condivise e salvale singolarmente. Sono escluse le varianti di famiglia.

## Procedura

1. Scegli **Inserisci componente** per aggiungere una parte o un sottoassieme. Individua l’occorrenza nell’albero.
2. Apri **Proprietà** per l’occorrenza. Attiva il campo di riferimento del componente, seleziona la geometria e poi il riferimento corrispondente nell’assieme che lo contiene.
3. Scegli il vincolo proposto e impostane il valore. Aggiungi riferimenti indipendenti fino a lasciare libere solo le traslazioni e le rotazioni desiderate.
4. Controlla il posizionamento e conferma con **OK**. **Annulla** scarta le modifiche e ripristina le posizioni precedenti, anche per i componenti dipendenti.
5. Fai clic con il pulsante destro sul componente e scegli **Attiva** per modificarlo nell’assieme. Un segno di spunta verde accanto ad **Attivo** indica il contesto di modifica. **Apri** mostra il documento di origine in una scheda separata. Scegli di nuovo **Attivo** oppure **Torna all’assieme** per tornare indietro.

Quando scegli un riferimento, gli spigoli e i punti visibili vicini al puntatore precedono la faccia. Puoi selezionare un asse anche attraverso il materiale. Scorri le opzioni con il pulsante destro e conferma con il sinistro.

## Tagliare e riutilizzare i profili del telaio

1. Salva l’assieme, scegli **Struttura a telaio** e seleziona uno schizzo. Scegli un profilo e fai clic su **Assegna a tutti**. Per una singola asta, inserisci l’angolo in gradi nel campo **Rotazione**.
2. Per un giunto a T tra un montante e un arco, seleziona il nodo. Nella riga del montante scegli **Taglia secondo il profilo** e imposta il valore di **Gioco di saldatura**. Se l’arco è un tubo curvato, il taglio ne segue la superficie esterna. Se l’asta diritta incontra l’estremità dell’arco formando un angolo, puoi scegliere **Giunto a mitra**. Le larghezze dei due profili determinano il piano di taglio.

Per un giunto a V, disegna la traversa continua con un unico segmento. Fai terminare i due puntoni nello stesso punto interno al segmento, arrivando dallo stesso lato. ZC rifila entrambi i puntoni sulla traversa e calcola il taglio a mitra tra loro in base alle rispettive larghezze.

Nella vista d’insieme fai clic su **Trova corrispondenze**. Controlla le coppie proposte e fai clic su **Usa corrispondenze**. La dicitura `02 ← 01` indica un’altra occorrenza della parte 01 nella posizione 02.

![Telaio rettangolare con quattro posizioni e due parti distinte](../images/it/frame-copies.png)

Per una **Specchiatura** o una **Serie**, attivate il campo di origine e fate clic sulla riga del telaio nell’albero. L’intero telaio occupa una riga. Dopo una modifica dello schizzo, controllate i nuovi profili nelle proprietà del telaio e confermate con **OK**. Entrambe le operazioni li includono automaticamente. Per copiare solo un profilo, selezionatelo singolarmente. Sciogliendo il telaio, i profili attuali restano come origini separate. **Annulla** ripristina il collegamento al telaio.

Per portare un foro sul lato opposto, seleziona la copia e modifica **Orientamento copia**. Verifica entrambe le estremità. La copia mantiene i tagli della parte condivisa, quindi può rimanere uno spazio o crearsi una sovrapposizione. Per ripristinare i tagli previsti per quella posizione, scegli **Indipendente** in **Parte assegnata**.

Dopo aver sciolto il telaio, puoi modificare le quote ordinarie nell’occorrenza selezionata. Le modifiche si applicano a tutte le occorrenze della stessa parte. Quando apri le **Proprietà** di una funzione con un riferimento esterno all’assieme, ZC torna all’occorrenza in cui hai creato il riferimento.

## Azionare un quadrilatero sferico

Salvare [Spherical-4R.asmz](../../../examples/mechanisms/spherical-four-bar/Spherical-4R.asmz) e le otto parti nella stessa cartella. Aprire l’assieme, scegliere **Meccanismi** e attivare **Spherical 4R** nell’albero. Selezionare **Valuta vincoli** e **Avvia motore**. La manovella compie un giro in sei secondi mentre il bilanciere oscilla.

I quattro assi di rotazione devono passare per un unico punto. Fissare il telaio e usare un solo azionamento. In caso di singolarità o di posizione irraggiungibile viene mantenuta l’ultima posizione valida. L’esempio mostra la cinematica senza verificare il contatto fra solidi.

## Chiusura di un quadrilatero articolato piano

Fissa il telaio e collega la manovella e il bilanciere a due perni distinti del telaio. Nelle **Proprietà** della biella allinea il primo foro al perno della manovella. Per l’ultimo vincolo di coassialità seleziona il secondo foro e il perno del bilanciere. Gli assi devono essere paralleli e il bilanciere deve poter ruotare. Se esistono due soluzioni, scegli quella desiderata nell’anteprima. **OK** salva insieme entrambi i posizionamenti. **Annulla** li ripristina entrambi. Se la biella non raggiunge il perno, modifica l’angolo della manovella o controlla l’interasse dei perni.

## Tangenza di una sfera o di un cilindro a un piano

Seleziona una faccia sferica o cilindrica su un componente e una faccia piana o un piano di riferimento sull’altro. Nella riga compare automaticamente **Tangente**. Il componente mobile può contenere la superficie curva oppure il piano. Cambia lato per scegliere da quale parte del piano avviene il contatto. Le due icone a forma di occhio permettono di esaminare i riferimenti separatamente. Conferma con **OK**.

Alla sfera restano cinque gradi di libertà. Al cilindro ne restano quattro perché il suo asse rimane parallelo al piano a una distanza pari al raggio. La tangenza non lega la rotazione alla traslazione come nel rotolamento senza strisciamento. Non prevede scostamenti né limiti. Il contatto si riferisce al piano di supporto, senza verificare il contorno della faccia o le collisioni con altre geometrie.

![Cilindro tangente a un piano con quattro gradi di libertà residui.](../images/dialogs/it/tangent-cylinder.png)

Cilindro tangente a un piano con quattro gradi di libertà residui.

![Sfera tangente a un piano con cinque gradi di libertà residui.](../images/dialogs/it/tangent-sphere.png)

Sfera tangente a un piano con cinque gradi di libertà residui.

## Verifiche

Solo l’assieme che contiene direttamente un componente ne definisce la posizione. Per modificare i posizionamenti interni di un sottoassieme, attivalo prima. La scena principale rimane visibile come contesto e la geometria esterna funge da riferimento in sola lettura.

Le occorrenze mostrano la geometria calcolata della parte. Usa **Rigenera** per risolvere i vincoli e aggiornare le operazioni dell’assieme. Il passaggio da una scheda all’altra non avvia il calcolo. Crea le nuove lavorazioni sul materiale nella parte.

Vedi [Procedura per gli assiemi](../../USER_MANUAL.md#basic-assembly-workflow) e [Riferimenti di assieme](../../ASSEMBLY_REFERENCES.md).

[FEM di assieme](assembly-fem.md)

## Percorso e flusso nei tubi

Salvare l’assieme. In **Percorso** selezionare uno schizzo e una curva 3D. Per un percorso continuo usare segmenti e archi di cerchio complanari. Scegliere un tubo tondo, ad esempio CHS 42,4 × 2,5. Impostare le lunghezze minima e massima dei tratti rettilinei oppure ereditarle dal profilo. Includere i raccordi esistenti tramite le porte. Verificare che ogni giunto a T abbia un foro passante.

In **Simulazioni → CFD → Rete di tubazioni (1D)** scegliere il percorso e un liquido. Per una T orizzontale con tre rami da 200 mm, impostare la pressione totale in ingresso a 250 Pa ed entrambe le uscite su **In atmosfera**. Fare clic su **Calcola**. La portata in ingresso di 4,392 m³/h si divide in parti uguali. I valori positivi indicano un afflusso. Nel tubo isolato in figura la portata è nulla.

![Portata e pressione alle cinque estremità](../images/it/pipe-network.png)

La densità rimane costante anche per l’aria a bassa velocità. Un raccordo può fornire `FLOW_ZETA` oppure, per i liquidi, `FLOW_KV`. Per i tubi diritti selezionare l’opzione FEM prima di **OK** per trasferire la pressione statica media su ciascuna parete interna. Aggiungere vincoli e collegamenti in FEM. Ripetere il trasferimento se il flusso cambia.

## Ripetizione elicoidale

Per otto quarti di spira incluso l’originale, allineare Z all’albero. In **Ripetizione** circolare deselezionare **Cerchio pieno**. Per un passo di 300 mm indicare 90° e impostare **Avanzamento assiale per passo** a 75 mm. Per la ripetizione lineare lungo Z inserire una distanza di 75 mm e **Rotazione per passo** di 90°.

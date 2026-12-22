# CAM

## Prima di iniziare

In una parte prepara i corpi calcolati del grezzo, del pezzo finito e delle eventuali attrezzature di fissaggio. Disattiva il corpo corrente per accedere a **Crea lavorazione CAM**. Per fresare una tasca o un contorno prepara prima uno schizzo nativo del profilo.

## Procedura

1. Scegli **Crea lavorazione CAM**. Seleziona il grezzo, il pezzo finito e le attrezzature. Posiziona il sistema di riferimento di lavoro.
2. Apri **Macchina** e **Utensili CAM**. Verifica le corse, la geometria degli utensili, i parametri di taglio e lo scostamento dello zero pezzo. Se necessario, in **Schizzi di serraggio** definisci gli schizzi di contatto e della sommità delle ganasce, indicando il lato di ciascuno.
3. In **Operazioni di lavorazione** scegli **Aggiungi spianatura**, **Aggiungi tasca**, **Aggiungi contorno** o **Aggiungi operazione manuale**. Per una tasca o un contorno attiva il campo **Profilo di lavorazione** e seleziona uno schizzo precedente nell’albero o nella vista. Imposta utensile, livelli superiore e inferiore, incrementi di profondità, sovrametalli, altezza di sicurezza e verso del percorso. Per una tasca imposta **Passo laterale**. Per un contorno scegli **Interno** o **Esterno**. Controlla l’ordine delle operazioni. **OK** nell’editor aggiorna la bozza. Conferma anche con **OK** nella configurazione per salvare le modifiche.
4. Scegli **Calcola lavorazione CAM**. Controlla il programma NC generico, i movimenti associati dell’utensile e il grezzo residuo calcolato.
5. Esamina i rapporti sulle collisioni e sul serraggio. **Esporta testo NC generico…** produce un programma generico da adattare al controllo numerico della macchina.

## Verifiche

Dopo il calcolo premi **Inizio** per seguire il blocco NC evidenziato e l’utensile.
**Pausa** mantiene la posizione e **Interrompi** riporta all’inizio. Il cursore
superiore scorre il programma, quello inferiore il singolo movimento. La velocità varia
da 0,25× a 50×. La durata stimata usa lunghezze e avanzamenti, inclusi i rapidi. Esclude
i cambi utensile e l’accelerazione del mandrino. Il grezzo residuo mostra il risultato
finale del calcolo.

Per esaminare un tornio, importa `Machines/Turning/Two_axis_lathe.prtz` nell’editor
della macchina. Apri separatamente `Fixtures/Chucks/Spindle_three_jaw.prtz` per
controllare il mandrino e l’autocentrante a tre griffe. Entrambi gli esempi sono
modificabili. Il posizionamento è manuale e il calcolo dei percorsi di tornitura non è
ancora disponibile.

Le traiettorie gialle indicano l’avanzamento di taglio, le linee rosse tratteggiate i movimenti rapidi. Il calcolo esplicito controlla i limiti della macchina e simula l’asportazione del materiale. L’esame passo per passo del risultato riutilizza la simulazione.

La fresatura di tasche e contorni è una lavorazione 2,5D a tre assi. Utilizza regioni chiuse di schizzi nativi paralleli al piano XY della configurazione, comprese isole e regioni separate. Occorre un utensile con parte tagliente cilindrica a fondo piano. L’ingresso avviene in affondamento e prima dei trasferimenti l’utensile risale all’altezza di sicurezza. La tolleranza del percorso limita l’approssimazione delle curve non circolari. Le rette e gli archi di cerchio conservano la traiettoria analitica.

Gli **Schizzi di serraggio** definiscono regioni orientate di esclusione e di contatto e i controlli sulla sommità delle ganasce. I corpi delle attrezzature sono ulteriori ostacoli. Si verifica una collisione se il tagliente o il gambo interseca un’attrezzatura o un volume escluso. L’asportazione sotto la sommità delle ganasce e la perdita di contatto generano avvisi distinti. Il contatto geometrico residuo non dimostra che la forza di serraggio sia sufficiente. Un risultato con collisioni non può diventare il grezzo di una configurazione successiva.

**Annulla** scarta le modifiche in corso. Riaprendo un risultato aggiornato, la simulazione non si ripete. Le operazioni manuali consentono movimenti lineari e circolari nel piano XY. Mancano i postprocessori specifici per i controlli numerici, la tornitura, le lavorazioni a 4 o 5 assi, l’ingresso adattivo o in rampa, il posizionamento automatico dei dispositivi di serraggio dalla libreria e la conversione di solidi arbitrari in utensili. Il codice NC generico non è pronto per l’esecuzione in macchina.

Vedi [Procedura CAM](../../USER_MANUAL.md#first-stage-cam-workflow) e [Fresatura dei profili](../../CAM_BODY_DESIGN.md#profile-milling-stage-2026-11-26).

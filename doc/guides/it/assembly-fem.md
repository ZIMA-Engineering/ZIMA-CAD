# Analisi FEM dell’assieme

Avvia **Crea analisi FEM** in un assieme. Conferma le sorgenti e i collegamenti, poi assegna i vincoli e i carichi ai corpi interessati. Genera la mesh con elementi T4 o T10 ed esegui un’analisi statica lineare. Dopo aver modificato una sorgente, rigenera esplicitamente l’assieme e ripeti il calcolo.

## Ambito della selezione

Per la prossima selezione scegli un’intera occorrenza della parte oppure un singolo corpo risultante. Indica l’occorrenza desiderata nell’albero o nella vista.

## Sorgenti e materiale

Esamina ogni riga con l’icona dell’occhio. Una parte intera comprende anche i corpi risultanti nascosti, purché non siano sospesi. I corpi utilizzati da un’operazione booleana contribuiscono solo attraverso il risultato. Il materiale è quello della parte.

## Trasferimento del carico

Aggiungi un collegamento solidale e seleziona due corpi che condividono una superficie. Il solo posizionamento o il contatto lungo uno spigolo non bastano a trasferire il carico.

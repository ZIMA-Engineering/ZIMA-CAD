# Sweep

## Prima di iniziare

Attiva un corpo modificabile in una parte. In base al percorso scegli uno dei tre comandi **Sweep 2D**, **Sweep 3D** o **Sweep elicoidale**.

## Procedura per lo sweep 2D

1. Posiziona la funzione e scegli il piano del percorso **XY / XZ / YZ**.
2. Apri lo schizzo del percorso e traccia una catena continua aperta o, se supportata, chiusa. Un percorso aperto può iniziare lontano dall’origine. Il verso di tracciamento determina la prima sezione. Termina lo schizzo.
3. Apri lo **Schizzo** della prima sezione e disegna un profilo non vuoto. Il piano della sezione è perpendicolare alla tangente al percorso.
4. Aggiungi le altre sezioni necessarie. Una sezione vuota eredita il profilo precedente. Per chiudere un percorso si riutilizza il primo profilo. Un profilo diverso crea una transizione.
5. Scegli un corpo, una parete sottile o una faccia. Verifica l’operazione sul materiale e conferma con **OK**. **Annulla** scarta le modifiche.

## Verifica

Per una parete sottile indica lo spessore e il lato. Una superficie resta aperta alle estremità e consente solo l’aggiunta. Nello sweep 3D usa l’ordine dei punti per far corrispondere i contorni dei profili. Per lo sweep elicoidale definisci il cerchio di base e il punto di partenza, la guida radiale, il passo e la sezione.

La precisione personalizzata modifica la tolleranza di approssimazione del corpo in millimetri e incide sulla geometria calcolata. Scegli un valore adeguato alla precisione richiesta.

Consulta [Sweep 2D](../../SWEEP_2D.md), [Sweep 3D](../../3D_CURVE_AND_SWEEP.md) e [Sweep elicoidale](../../HELICAL_SWEEP.md).

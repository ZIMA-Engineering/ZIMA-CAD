# Fillet y Chamfer

## Antes de empezar

Tener un sólido calculado en un cuerpo de parte editable activo. Estos comandos seleccionan los bordes del cuerpo de entrada real en su posición histórica.

## Pasos

1. Elija **Redondeo** o **Chaflán**. Creación y posterior edición utilizan la misma ventana Propiedades del comando.
2. Haga clic en los bordes de entrada necesarios para añadirlos o eliminarlos, y revise la lista seleccionada.
3. Para Fillet, elija un radio R constante o una variable R1 → R2 y verifique la dirección. Para Chamfer, elija A × A, A × B o A + ángulo; verifique el lado de referencia para los valores asimétricos.
4. Seleccionar **ZIMA** o **OCCT** y revisar los segmentos de tangente recolectados automáticamente. La eliminación de una fila elimina sólo ese segmento del borde; ZIMA no cambia a OCCT después de un cálculo fallido.
5. Confirmación **OK** para calcular. **Cancelar** descarta el cambio pendiente.

## Qué hacer para comprobar

El resultado debe seguir los bordes previstos y el lado. Propiedades de reapertura muestra la entrada afilada anterior para que los bordes puedan ser reparados o reemplazados. Hacer doble clic en un Fillet expone sus dimensiones del parámetro.

Un fallido primero OK reporta el error y mantiene abierto el proyecto. Un segundo sin cambios OK puede mantener una definición estructuralmente válida como no resuelta; eso no hace que su geometría sea válida. Repararlo a través de Propiedades.

Véase [uso de los malos tratos](../../USER_MANUAL.md#fillet-and-chamfer) y [Reglas del parámetro](../../EDGE_TREATMENT_COMMANDS.md).

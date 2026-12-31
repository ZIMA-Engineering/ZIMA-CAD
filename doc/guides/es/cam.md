# CAM

## Antes de empezar

Preparar acciones calculadas y equipos de destino en una Parte, más cuerpos de fijación cuando sea necesario. Desactivar el cuerpo actual para alcanzar **Crear CAM**. Para el fresado de bolsillo o contorno, prepare un perfil nativo anterior Sketch.

## Pasos

1. Elija **Crear CAM**. Seleccione stock, objetivo y accesorios, luego coloque el marco de trabajo de la configuración.
2. Abrir **Máquina** y **CAM herramientas**. Revisar los límites de viaje, la geometría de herramientas, las condiciones de corte y el offset de origen de trabajo. Cuando sea necesario, definir el contacto y los escarabajos de la mandíbula y sus lados orientados en **Esbozos de sujeción**.
3. In **Operaciones de mecanizado**, elegir **Añadir orientación**, **Añadir bolsillo**, **Añadir contorno** o **Agregar la operación manual**. Para un bolsillo o contorno, haga clic en **Perfil de mecanizado** campo de referencia y seleccionar un Sketch anterior en el árbol o la vista. Establecer la herramienta, niveles superiores e inferiores, incrementos de profundidad, prestaciones, limpieza y dirección de herramientas. Listo **Pase** para un bolsillo; para un contorno, elegir **Dentro** o **Afuera**. Orden de revisión. El editor **OK** devuelve los cambios en el borrador de configuración; confirme la configuración **OK** para comprometerlos.
4. Elija **Calcular CAM**. Inspección de la **Programa de CN genérico**, movimiento de herramienta asociado y balanceado stock restante.
5. Revise informes de colisión y fijación. Uso **Exportar texto genérico NC…** sólo con su significado genérico-programa declarado.

## Qué hacer para comprobar

Después del cálculo, pulse **Inicio** para seguir el bloque NC destacado y la herramienta.
**Pausa** mantiene la posición. **Para** regresa a la primera jugada. Arrastre el deslizador superior para buscar a través del programa o el deslizador inferior para inspeccionar un solo movimiento. Gamas de velocidad de reproducción desde 0.25× a 50×. La estimación del tiempo utiliza longitudes de ruta y alimentación programada, incluidos los rápidos. Excluye los cambios de herramienta y la aceleración del husillo. El stock restante muestra el resultado final calculado a lo largo de la reproducción.

Para revisar una configuración de inflexión, importar `Machines/Turning/Two_axis_lathe.prtz` en el editor de máquinas. Abrir `Fixtures/Chucks/Spindle_three_jaw.prtz` por separado para inspeccionar la husillo, el chuck y tres mandíbulas. Ambos ejemplos son editables. La colocación es manual y no se pueden calcular las trayectorias de giro.

Los caminos amarillos representan la alimentación de corte; los caminos rojos rotos representan el movimiento rápido. El cálculo de los gastos comprueba los límites de la máquina y simula el material barrido; el paso a través del resultado no recalcula el material.

El fresado de bolsillo y contorno es de tres ejes, mecanizado 2,5D de regiones nativas cerradas Sketch paralelo al plano XY, incluyendo islas y bucles desconectados. Requiere una porción de corte plano cilíndrico. La entrada utiliza un émbolo de corte y las transferencias retractan a la limpieza. **Tolerancia en el camino** limita la aproximación de curvas no circulares; líneas y arcos circulares conservan caminos analíticos.

Clamping Sketches define regiones de exclusión orientadas/contacto y controles en la parte superior de la mandíbula. Los órganos de fijación reales siguen siendo obstáculos adicionales. Una intersección cutter o con un volumen de fijación o exclusión es una colisión. La eliminación por debajo de la parte superior de la mandíbula y la pérdida de contacto generan advertencias distintas; el contacto geométrico restante no demuestra suficiente fuerza de retención. Los resultados de la coagulación no pueden convertirse en acciones para una configuración posterior.

Configuración **Cancelar** descartes pendientes ediciones. La reapertura de un resultado actual no repite simulación. Apoyo a las operaciones manuales lineales y movimiento circular XY. Los postprocesadores de control, giro, movimiento de 4/5 ejes, entrada adaptativa/amplificada, colocación automática de la biblioteca y conversión de herramientas sólidas arbitrarias siguen sin estar disponibles. La exportación Genérico NC no es un código de máquina listo para el controlador.

Véase [Corrientes de trabajo CAM](../../USER_MANUAL.md#first-stage-cam-workflow) y [perfil actual de fresado](../../CAM_BODY_DESIGN.md#profile-milling-stage-2026-11-26).

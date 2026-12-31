# Ensamblaje FEM

Corre **MEF de sólidos** en una Ensamblaje. Confirme las fuentes y bonos, luego asigne restricciones y cargas a los cuerpos previstos. Mesh con T4 o T10 y ejecutar un análisis estático lineal. Después de editar una fuente, regenerar explícitamente la Ensamblaje y repetir el cálculo.

## Alcance de selección

Elija una ocurrencia completa de la Parte o un único Cuerpo resultante para el próximo elegido. Seleccione la ocurrencia prevista en el Árbol o Vista.

## Fuentes y materiales

Inspeccione cada fila con el ojo. Toda una parte incluye cuerpos resultantes ocultos y sin presión. Las entradas de Booleano consumadas se contabilizan sólo a través del resultado. La Parte suministra el material.

## Transferencia de carga

Añadir una conexión atada y elegir dos cuerpos compartiendo una superficie. El lugar o el contacto de bordes por sí solo no puede transferir carga.

## Una tregua espacial de los bocetos

Elija **MEF de barras** sobre el **FEM** grupo. En la vista 3D, elegir cada ocurrencia de la pieza. Cambiar a Body o Sketch y hacer clic en una línea para refinar la selección. Confirme con **OK**. Assign soporta y carga directamente a los nodos resultantes. ZC utiliza sus posiciones en la Ensamblaje. Elija si los miembros que intersectan comparten un nodo. Los miembros que cruzan sólo en proyección permanecen separados. Confirmar y salvar a la Ensamblaje. Ver el [ejemplo de puente](fem.md#warren).

Para doblar y torsión, active **Estructura 3D con articulaciones rígidas**. Enter [momentos nodales](fem.md#frame) en los ejes mundiales de la Ensamblaje.

## Soldadura de resistencia

Dibuja un camino continuo, sin marcar de líneas y arcos circulares en un Asamble Sketch en el plano de contacto. Elija **Soldado…** y **Soldado 3D**, entonces seleccione **Soldadura de resistencia**. Escoja ambas caras de hoja con toque y elija el Sketch en **Camino del mar**.

Enter la anchura completa. Para 4 mm, permite 2 mm a cada lado y alrededor de los extremos. Mantenga la tira clara de agujeros y bordes de hoja. Confirme con **OK**. Incluye ambas láminas y la soldadura en **MEF de sólidos**. Sólo la carga de transferencias de tira. La soldadura no añade masa. Después de una edición Sketch, regenerar y remesh.

![Soldadura de resistencia](../images/es/seam.png)

## Finales de una soldadura continua

Seleccione ambas caras de articulación. Usted puede elegir una copia particular de la parte en un patrón de la Ensamblaje. Manténganse **Longitud total** seleccionados y habilitados **Límites de soldadura** para una carrera recta. Haga clic en el campo de inicio o final y seleccione una cara, un borde recto o un vértice. Deja un campo vacío para mantener el final original.

Un plano recorta el depósito en su propio ángulo. Limpiar la casilla de verificación de bordes para ese extremo para cortar perpendicular a la soldadura en su lugar. Un vértice proyecta sobre el eje de soldadura. Un borde recto utiliza su punto más cercano al eje. Elija un vértice si el borde es paralelo.

Uso **Agregar segmento** para incluir el lado opuesto de una costilla. Para una doble bifurcación, mantenga la misma tierra recta y elija la maravilla opuesta. Regenerar después de mover un apoyo. Sólo las caras articulares transfieren carga.

![Finales de una soldadura continua](../images/es/weld-limits.png)

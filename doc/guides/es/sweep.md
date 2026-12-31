# Barrido

## Antes de empezar

Activar un cuerpo de parte editable. Elija **Barrido 2D**, **Barrido 3D** o
**Barrido helicoidal** según el camino que necesitas; son herramientas separadas.

## Pasos: 2D Sweep

1. Coloque el contenedor y seleccione su **XY / XZ / YZ** Un avión de ruta.
2. Abrir **Esbozo de ruta…**. Dibujar un camino abierto conectado o una cadena cerrada con soporte. Un camino abierto puede comenzar lejos del Origen; su dirección autorizada determina la primera estación. Termina el Sketch.
3. Abre la primera estación **Croquis** y definir un perfil no vacío. Su plano es perpendicular al camino tangente.
4. Añadir perfiles posteriores donde sea necesario. Una estación posterior vacía hereda el perfil anterior; la estación de cierre de una ruta cerrada utiliza el primer perfil. Un perfil suministrado diferente crea una transición.
5. Seleccionar **Cuerpo**, **Función delgada** o **Cara**, revisar la operación material y confirmar **OK**. **Cancelar** descartes pendientes de edición.

## Qué hacer para comprobar

Un resultado de paredes delgadas necesita un grosor y un lado; un resultado superficial es sin tapar y aditivo solamente. En el barrido 3D, uso **Orden de punto** para coincidir con los límites de perfil. Helix Sweep requiere su círculo base/punto de arranque, guía radial, campo y sección transversal.

**Precisión personalizada** cambios cuerpo tolerancia de aproximación en los milímetros, no sólo mostrar calidad. Preserve la precisión requerida por su modelo.

Véase [Barrido 2D](../../SWEEP_2D.md), [Barrido 3D](../../3D_CURVE_AND_SWEEP.md) y [Sudoración helicoidal](../../HELICAL_SWEEP.md).

## Manguera o cable

In **Propiedades de flexibilidad**, seleccione **Manguera o cable**. Escoja una cara o el elemento Árbol de un barrido sólido abierto 2D o 3D. Use un Cuerpo separado para este barrido. Establece el radio de curvas mínimo, o introduce 0 para deshabilitar el cheque. Un sesgo de 0,5 distribuye el arco simétricamente.

Elija **Pruébalo** y arrastrar el control púrpura. El último final se mueve a lo largo de su acorde. Cada intervalo mantiene su longitud. Agarres intermedios permanecen puestos y permiten la rotación a menos que un 3D tangente solucione la dirección. Para el viaje lineal, puede vincular la entrada a una articulación deslizante. Una manguera de taut limita el viaje. Una curva imposible conserva la última pose válida.

![Manguera o cable](../images/es/hose.png)

In **Propiedades del mecanismo**, elegir **Añadir entrada flexible**. Seleccionar **Moving fits** para la manguera y elegir un miembro del mecanismo para cada extremo. Seleccione la manguera misma para mantener un extremo fijo relativo a su Cuerpo. La posición inicial establece el offset y la orientación de montaje. Coloque los extremos en los accesorios y deje el listón para doblar antes de comenzar. Después de preparar el movimiento, arrastre un ajuste en movimiento o gire sus anillos dentro de las libertades conjuntas disponibles. X sigue al tangente.

![Moving fits](../images/es/hose-ends.png)

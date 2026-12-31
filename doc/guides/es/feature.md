# Extrusión, Revolución y Thin

## Antes de empezar

Activar un Cuerpo editable en una Parte. Las nuevas características materiales pertenecen a Partes, incluyendo una Parte activada dentro de una Ensamblaje.

## Pasos

1. Elija **Extruir** o **Revolución**. Establezca las referencias de colocación, plano base y cualquier avión offset en Propiedades.
2. Abrir **Croquis** y dibujar el perfil. Para Revolución, definir una línea de construcción verde como eje. El eje seleccionado se mantiene; de lo contrario, se utiliza la primera línea central elegible.
3. Termina el Sketch. Establezca la longitud de extrusión o ángulo de revolución e inspeccione la dirección mostrada por la vista previa.
4. Elija **Añadir** o **Subtracto**. Para las paredes, elija **Función delgada**, introducir el espesor y seleccionar su distribución lateral o simétrica.
5. Confirmación **OK** para calcular y comprometer. Uso **Cancelar** para descartar la definición pendiente.

## Qué hacer para comprobar

Un perfil cerrado puede crear un sólido; un perfil abierto utiliza un resultado de paredes delgadas o superficiales compatible. **Hasta…** requiere un objetivo válido alcanzado por la operación.
**A través de todo** está disponible para la resta. Compruebe el lado material seleccionado.

Reabrir **Propiedades** para editar. La vista muestra temporalmente la entrada antes de la función. Un solo clic selecciona; doble clic expone las dimensiones del parámetro.

Véase [Extrusión, Revolución y Thin](../../USER_MANUAL.md#extrusion-revolution-and-thin).

## Longitud del stock y dimensiones de la parte

En parte **Relaciones**, tipo `L = ` y elegir **Mediciones de la parte** entonces **Longitud de stock incluyendo las mitras**. Para una asignación de 5 mm en un modelo de milímetro, uso `L = model.stock_length + 5`. Editar la asignación existente si `L` ya se ha definido. Haga clic **OK** y regenerarse.

Stock recto utiliza la extensión del sólido terminado a lo largo de la dirección de extrusión incluyendo las mitras. Una curva circular utiliza la sección central entre los ángulos de corte extremo. Un círculo trimestral con un radio de 1.000 mm y extremos cuadrados se desarrolla a 1.570.796 mm. Agregue cualquier margen de proceso para doblar por separado.

`model.box_x`, `model.box_y` y `model.box_z` dar las dimensiones de unión a lo largo de los ejes de la Parte, útil para comprobar la limpieza. Una longitud de stock común no está disponible para múltiples cuerpos.

![Longitud del stock y dimensiones de la parte](../images/es/length.png)

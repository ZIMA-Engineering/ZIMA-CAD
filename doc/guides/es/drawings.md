# Planos

## Antes de empezar

Preparar una parte o una Ensamblaje de origen. Un dibujo (`.drwz`) almacena su enlace fuente, hojas, vistas y anotaciones.

## Iniciar archivos y ver defectos

In **Ajustes mundiales > Plano**, elegir un dibujo de inicio (`.drwz`) con sus sábanas, marco y bloque de título. **Navega**, **Crear nuevo** y **Abierto para la edición** seleccionar o editar la plantilla. Crear/Abrir también guarda la configuración. Un dibujo inicial no contiene fuentes de modelo ni vistas.

Elija la vista frontal inicial, espalda, izquierda, derecha, superior, inferior o asimétrica, su estilo de visualización y los bordes tangentes (tick, delgado o escondido). Estos defectos aparecen en la vista previa de colocación. Con **Propiedades abiertas después de colocar una vista** deshabilitado, un clic de colocación crea la vista directamente. Escape cancelaciones. Las vistas proyectadas heredan la configuración de sus padres.

![Iniciar archivos y ver defectos](../images/dialogs/es/drawing-settings.png)

## Pasos

1. Elija **Archivo > Nuevo**, seleccione **Plano** en el cuadro de diálogo e ingrese un nombre. Confirmación **OK** y seleccionar el modelo fuente, o utilizar **Plano** en el encabezado Árbol de la fuente abierta.
2. Revise el formato de hoja, marco y bloque de título. **Formato** cambia la hoja activa; el fondo **+** añade otra hoja.
3. Elija **Insertar vista** y colocar la vista. Si Propiedades abre, revise la orientación, escala y configuración de visualización, confirme **OK**.
4. Agregue las dimensiones y el texto requeridos. **Mostrar u ocultar cotas…** expone las dimensiones de fuente soportadas, ejes y geometría auxiliar en una vista seleccionada.
5. Guardar el dibujo, luego utilizar la exportación adecuada para PDF, hoja actual DXF o una imagen de hoja/región.

## Qué hacer para comprobar

Verificar la escala, las referencias de anotación y el texto legible antes de exportar. La hoja X aumenta a la izquierda desde el origen inferior derecho; esto es intencional. Cambiar el formato preserva esa convención de anclaje.

Ver Propiedades también edita las vistas existentes. Cancela los descartes pendientes de cambios. Uso **Regenerar** para actualizar los datos de la fuente actual. Una referencia perdida se vuelve sin resolver en lugar de adjuntar silenciosamente a otro borde.

Véase [Dibujo del flujo de trabajo](../../USER_MANUAL.md#basic-drawing-workflow) y [Planos](../../DRAWINGS.md).

## Formato de hoja de página

Seleccione A3 en la lista de formato. En una fábrica Dibujo, retrato A4 (210 × 297 mm) cambios en el paisaje A3 (420 × 297 mm). Las actualizaciones del marco y el bloque de título se mantiene anclado a la derecha. Si un marco personalizado carece de una variante única que coincida, elija un marco adecuado primero.

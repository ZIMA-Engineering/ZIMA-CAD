# Rendir

## Antes de empezar

Calcular los cuerpos sólidos fuente en una parte, o abrir una Ensamblaje con componentes calculados. Establecer sus colores y apariencia, luego organizar una vista inicial.

## Pasos

1. Activar la raíz de la Parte o la propia Ensamblaje y elegir **Crear renderizado**.
2. Manténganse **Cuerpos visibles**, o uso **Cuerpos seleccionados** elegir fuentes explícitas. En una Ensamblaje estas opciones son **Componentes visibles** y **Componentes seleccionados**. Establecer dimensiones de imagen y calidad de muestreo, luego confirmar **OK**.
3. Añadir o editar cámaras y luces según sea necesario. Seleccione la cámara activa en propiedades Render.
4. Elija **Renderizar imagen**. La pestaña Render separada muestra el progreso y el resultado; **Galería de renderizados** reopens esa pestaña.
5. Exportar la imagen completada como PNG o JPEG. Uso **Guardar en la parte** cuando también desea retener la instantánea dentro de la Parte nativa, o **Ahorro a la Ensamblaje** para una Ensamblaje. Guardar el documento para almacenar la galería en `.prtz` o `.asmz`.

Soporte de campos fuente de explicit árbol / vista selección, reemplazo, inspección ocular independiente y eliminación. Los componentes repetidos y anidados mantienen sus propias posiciones, colores y texturas. Rendering no cambia sus posiciones de construcción.

![Propiedades de montaje Render](../images/dialogs/es/assembly-render.png)

Los símbolos de cámara y luz mantienen su tamaño de pantalla a medida que se acercan en Partes y ensamblajes. Sobre un símbolo o seleccionalo para resaltar su contorno en cyan.

## Qué hacer para comprobar

Rendering utiliza una instantánea de geometría ya calculada. Las ediciones de fuentes no reescribir una imagen más antigua. Cerrar la pestaña Render deja su trabajo en funcionamiento;
**Deja de renderizar** lo cancela, y cerrar el documento de propiedad para el trabajo.

Más muestras pueden reducir el ruido visible. Las imágenes retenidas siguen siendo registros históricos y aumentan el tamaño del documento. La animación y la refracción de vidrio permanecen fuera de este ámbito. Las escenas de la Ensamblaje son un seguimiento del desarrollo; véase el registro de verificación vinculado para su disponibilidad.

Véase [Rendir](../../RENDER.md).

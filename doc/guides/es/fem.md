# FEM

## Antes de empezar

Prepare un cuerpo sólido calculado en una parte y asigne propiedades materiales adecuadas. Elija un análisis que coincida con el modelo físico soportado.

## Pasos

1. Abrir **Simulaciones** → FEM → **Crear sólido FEM** en el Árbol. Seleccione el cuerpo fuente y el análisis, luego confirme con **OK**.
2. Definir sus condiciones: restricciones mecánicas, fuerzas o presión para un caso mecánico; condiciones térmicas soportadas para la conducción de calor.
3. Generar explícitamente la malla de volumen. Revise el diagnóstico de malla antes de resolver.
4. Ejecute el botón de análisis adecuado en el panel FEM: **Estática lineal**, **Análisis térmico Steady-state**, **Análisis térmico-mecánico**.
5. Seleccione los resultados de desplazamiento, estrés o temperatura según corresponda. Inspeccione los extremos y coloque los puntos de medición; compare resultados después del refinamiento de malla.

## Qué hacer para comprobar

El análisis mecánico es estático isotropic lineal-elástico de pequeño desplazamiento. El análisis térmico es de estado estable. La expansión térmica opcional es un acoplamiento de tren pequeño en una sola dirección; el modo combinado también incluye fuerza y presión.

La magnificación de la deformación cambia la pantalla, no el desplazamiento calculado. La animación ilustra un caso estático, no dinámica. El contacto, la plasticidad, la calefacción transitoria y las propiedades dependientes de temperatura están fuera de este alcance.

Editar definiciones a través de Propiedades y recalcular cuando las entradas cambian. El ahorro nativo conserva las definiciones y referencias de medición compatibles FEM. Una malla o un solucionador exitoso funciona solo no demuestra la precisión de ingeniería.

Véase [FEM capacidades y límites](../../FEM_STATUS.md).

[Ensamblaje FEM](assembly-fem.md)

<a id="warren"></a>

## Un puente de truss desde dos bocetos

Abrir [Warren-12m .prtz](../../../examples/fem/Warren-12m.prtz). Abajo **FEM** en el árbol, doble clic **¡Truss 1** y elegir **Cálculo**.

**Nuevo miembro FEM** añade un estudio independiente. En la vista o árbol, haga clic en un elemento para seleccionarlo y haga doble clic para editarlo. Editar el tipo de articulación en un nodo y el soporte, fuerza o momento en su símbolo. Los miembros rectos comienzan con articulaciones enfiladas. Haga doble clic en un esquema de sección para editar sólo ese miembro.


Haga clic en un miembro para leer su fuerza axial y el estrés axial promedio σ = N/A. Un signo más significa tensión, un signo menos significa compresión y 0 significa fuerza axial insignificante. Haga clic en un nodo para leer desplazamiento y reacción.

Los 13 nodos y 23 miembros llevan cinco cargas descendentes de 10 kN cada uno. Haga clic en los nodos 1 y 13 para comprobar que cada reacción vertical es de 25 kN. El estrés axial excluye la flexión.

Uso **Mostrar deformación** y **Forma original** para comparar las dos formas. In **Animación de deformación**, establecer la escala a 1 para los desplazamientos reales. Playback interpola un resultado estático. Las fuerzas permanecen en la carga calculada.

Escoja el acorde o diagonal en la vista 3D para seleccionar todo su boceto. Cambiar a Cuerpo para seleccionar todos los dibujos en un cuerpo. Confirme con **OK**. Elija **Apoyo nodal** o **Fuerza** y haga clic en un nodo. Haga clic en un miembro para establecer sus propiedades con **Sección de miembros**. Para aplicar un momento, habilitar **Estructura 3D con articulaciones rígidas** al crear el estudio.

Abajo **Apoyo nodal**, elegir **Soporte Pinned** en el nodo 1. En el nodo 13 elegir **Soporte de rodillos** y conjunto **Dirección deslizante** a X. Esto libera X y todas las rotaciones mientras que la restricción Y y Z. Elija **Restricciones aduaneras** para otras combinaciones.


Enter restricciones, fuerzas en N, E en MPa y área A en mm2. Restricción Z en todos los nodos para una tregua de XY. Utilice las restricciones reales para un modelo espacial. Los miembros unidos por pin solo tienen fuerza axial. Confirme con **OK** y guardar el documento para mantener las entradas y la visibilidad de los símbolos. Cálculo de nuevo después de la reapertura.

### Asignar una sección de bibliotecas

Elija **Sección de asignación** en una Parte o Ensamblaje. Haga clic en varios miembros en la vista 3D. Haga clic de nuevo para eliminar a un miembro. Uso **Elija el perfil…** abrir una parte de las tablas de ingeniería. ZIMA-CAD lee el primer boceto del primer cuerpo. Use un solo área cerrada atada por líneas, arcos o círculos. Los agujeros están soportados.

Los esbozos de turquesa se sientan en los puntos intermedios miembros con sus centroides en los ejes. Enter el ángulo o uso ±90°. Para un marco, ingrese la constante de torsión J desde la tabla de sección en mm4. Área y momentos principales de inercia provienen del boceto. E y G permanecen sin cambios. **OK** guarda los contornos y ángulos con el estudio. Haga doble clic en un esbozo para rotarlo más tarde. **Mostrar secciones** cambia los contornos encendidos o apagados. Editar el área o los momentos de inercia se separa manualmente ese perfil.

### Miembros curvos

Seleccione un arco circular en el dibujo. ZIMA-CAD permite el marco rígido 3D y divide el arco en elementos cortos rectos para el análisis. Cada lapso entre las articulaciones conectadas sigue siendo seleccionable como un miembro. La sección sigue al tangente. Girar a mitad de arco. Cuando seleccione un arco resuelto, N y N/A consulte su punto medio. Estos valores pueden variar a lo largo de la curva y excluir el estrés de flexión. Utilice esta aproximación para los miembros delgados con un radio de curvatura grande relativo a la profundidad de la sección.

<a id="frame"></a>

## Aplicar un momento en un nodo

En una copia del puente, abierto **Ajustes de estudio…** y habilitación **Estructura 3D con articulaciones rígidas**. Mantener los bocetos existentes. Reiniciar el estudio aclara las cargas, soportes y secciones. Elija **Soporte cerrado** en el nodo 1. Seleccionar **Momento**, haga clic en el nodo 3 e ingrese 100000 en Mz para 100 N·m sobre Z global. Retroceda la señal para revertir el momento.


In **Sección de miembros**, comprobar E, A, G, Iy, Iz, torsión constante J y ángulo de sección. Los defectos suponen un cuadrado sólido y ν = 0.3. Cambiar A solo deja las otras propiedades sin cambios.

Elija **Cálculo**. Haga clic en un nodo para rotaciones θ en radians y momentos de reacción RM en ejes globales. Haga clic en un miembro para los momentos finales M1 y M2 en sus ejes locales. Guardar la Parte o la Ensamblaje para mantener las aportaciones.

# Ensamblaje

## Antes de empezar

Preparar partes nativas o subassemblies, luego crear una Ensamblaje (`.asmz`). Cada ocurrencia insertada tiene su propia identidad y colocación.

Activar el nombre de archivo para herramientas de documento o **Ensamblaje** para modelado. Haga doble clic en una rama o haga clic derecho y seleccione **Activar**. **Simulaciones** grupos **Mecanismos**, FEM, CFD **Análisis**.

Para conducir un codo, exponga el ángulo TURN en la Parte y BEND en el subassembly utilizando **Introducciones de componentes** en Relaciones. Conectar BEND a TURN y el padre ANGLE a BEND. Cambiar ANGLE de 90° a 45° y elegir **Regenerar**. Compruebe las fuentes compartidas antes de guardar cada uno. Se excluyen las variantes familiares.

## Pasos

1. Uso **Insertar componente** para agregar una parte o Ensamblaje anidada. Revise su ocurrencia en el Árbol.
2. Abre la ocurrencia **Propiedades**. Armar un campo de referencia componente, seleccione su geometría, luego seleccione la correspondiente referencia de propiedad-Assembly.
3. Elija el compañero ofrecido y el valor. Añádase referencias independientes hasta que se mantengan las libertades de traducción y rotación previstas.
4. Inspeccione la colocación y confirme **OK**. **Cancelar** descarte los cambios pendientes y restaura las colocaciones previas, incluidos los componentes dependientes.
5. Haga clic derecho en un componente y elija **Activar** para editarlo en su lugar. Un cheque verde al lado **Activo** marca el contexto de edición. **Abrir** muestra la fuente en una pestaña separada. Elija **Activo** de nuevo o **Volver al ensamblaje** para volver.

En campos de referencia, apuntar cerca de un borde visible o punto para elegirlo antes de su cara. También puede elegir un eje a través del material. Ciclos de clic derecho los candidatos, el clic izquierdo confirma.

## Trim y reutilizar los miembros del marco

1. Guardar la ensamblaje, elegir **Estructura de perfiles** y seleccionar un dibujo. Elija una sección y haga clic **Asignación a todos**. Seleccione un miembro para entrar en su ángulo en grados bajo **Rotación del perfil**.
2. Para una reunión de correo un arco en una junta T, seleccione el nodo. En la fila de correos elegir **Trim por sección** y establecer el **Saldo de soldadura**. Si el arco es un tubo doblado, el corte sigue su superficie exterior. En una esquina donde el miembro recto se encuentra con el extremo del arco en un ángulo, usted puede elegir **¡Mitre**. Ambos anchos de sección determinan el plano de corte.

Para una articulación V, dibujar el raíl continuo como un solo segmento. Finalizar ambos frenos en el mismo punto dentro del segmento, acercándose desde el mismo lado. ZC recorta ambos frenos al carril y corta un mitrato entre ellos basado en sus anchos.

En el clic de vista general **Encontrar coincidencias**. Revise los pares propuestos y haga clic **Use coincidencias**. La etiqueta `02 ← 01` marca una segunda ocurrencia de la Parte 01 en la posición 02.

![Marco rectangular con cuatro posiciones y dos partes distintas](../images/es/frame-copies.png)

Para un **Simetría** o **Patrón**, activar el campo fuente y haga clic en la fila de marco en el árbol. Todo el marco ocupa una fila. Después de cambiar un boceto, revise nuevos miembros en Frame Properties y confirme con **OK**. Ambas copias siguen automáticamente el nuevo número de miembros. Elija un miembro en su lugar para copiarlo solo. Disolver el marco mantiene a los miembros actuales como fuentes separadas. **Deshacer** restaura el enlace al marco.

Para poner un agujero en el lado opuesto, seleccione la copia y cambie **Orientación de copia**. Inspección de ambos extremos. La copia mantiene los cortes de la Parte compartida, que puede dejar una brecha o una solapadura. Para restaurar los cortes diseñados para esa posición, establecer **Parte asignada** a **Independiente**.

Después de disolver el marco, editar las dimensiones ordinarias en la ocurrencia seleccionada. Los cambios afectan a todos los casos de la misma Parte. Apertura **Propiedades** para una característica con una referencia de montaje externo le lleva a la ocurrencia donde se creó esa referencia.

## Conducir un 4-bar esférico

Manténganse [Spherical-4R .asmz](../../../examples/mechanisms/spherical-four-bar/Spherical-4R.asmz) y sus ocho partes en una carpeta. Abra la Ensamblaje, elija **Mecanismos** y activar **Esférico 4r** en el Árbol. Elija **Evaluar restricciones** y **Motor de arranque**. La manivela gira una vez en seis segundos mientras el rockero se balancea de ida y vuelta.

Los cuatro ejes revoltorios deben reunirse en un momento. Colocar la base y utilizar una unidad. Un comando singular o inalcanzable mantiene la última pose válida. El ejemplo demuestra cinemática y no verifica el contacto entre sólidos.

## Cierre de una conexión planar de cuatro barras

Colocar la parte del marco. Conecte la manivela y el rocker para separar los pivotes en el marco. En las Propiedades del acoplador, alinea su primer agujero con el pin de la manivela. Seleccione el segundo agujero y el pin de rockero para el último compañero coaxial. Los ejes deben ser paralelos y el rockero libre para girar. Cuando dos posiciones son posibles, cambiar entre ellos en la vista previa. OK ahorra ambas colocaciones juntas. Cancela restauraciones ambas. Si los pines están fuera de alcance, ajustar el ángulo de la manivela o comprobar el espaciamiento del pivote.

## Esfera o cilindro contra un avión

Seleccione una cara esférica o cilíndrica en un componente y una cara plano o plano dato en el otro. La fila ofrece **Tangente** automáticamente. O el soporte curvado o el plano puede pertenecer al componente móvil. Usar la palanca lateral para elegir qué lado del plano toca el soporte curvado; los dos controles de ojos inspeccionan las referencias independientemente. Confirme con **OK**.

Una esfera conserva cinco grados de libertad. Un cilindro retiene cuatro: su eje permanece paralelo al plano a una distancia igual a su radio. Tangency no un par de rotación a la traducción como rodadura sin deslizamiento. No tiene desplazamiento de distancia ni límites. El contacto se define en contra del plano de apoyo; no comprueba el límite facial trimado o las colisiones con otra geometría.

![Tangente Cilindro a un avión: cuatro grados restantes de libertad.](../images/dialogs/es/tangent-cylinder.png)

Tangente Cilindro a un avión: cuatro grados restantes de libertad.

![Esfera tangente a un plano: cinco grados restantes de libertad.](../images/dialogs/es/tangent-sphere.png)

Esfera tangente a un plano: cinco grados restantes de libertad.

## Qué hacer para comprobar

Sólo la Ensamblaje poseedora inmediata de un componente. Activar un subassembly antes de editar sus colocaciones internas. La escena de primer nivel se mantiene visible como contexto, y la geometría externa es sólo material de referencia.

La geometría actual calculada de la parte aparece en sus ocurrencias. **Regenerar** soluciona explícitamente a los compañeros y las operaciones de propiedad de la Ensamblaje; las pestañas de conmutación no. Las nuevas características materiales están autorizadas en las Partes, no a nivel de la Ensamblaje.

Véase [Corrientes de trabajo de la Ensamblaje](../../USER_MANUAL.md#basic-assembly-workflow) y [Referencias de la Ensamblaje](../../ASSEMBLY_REFERENCES.md).

[Ensamblaje FEM](assembly-fem.md)

## Flujo de ruta y tubería

Guardar la ensamblaje. In **Ruta**, seleccionar un boceto y una curva 3D. Use líneas y curvas circulares en un plano para una carrera conectada. Elija un tubo redondo como CHS 42.4 × 2.5. Establecer longitudes mínimas y máximas para piezas rectas o heredarlas del perfil. Incluir los accesorios existentes por sus puertos. Revise la abertura física en cada tee.

In **Simulación → CFD → Red de tuberías (1D)**, elegir la ruta y el líquido. Para un tee horizontal con tres patas de 200 mm, establece la presión total de entrada a 250 Pa y ambas salidas a **Abierto a la atmósfera**. Haga clic **Cálculo**. El flujo de entrada de 4.392 m3/h divide por igual. Valores positivos indican la entrada. La tubería separada en la imagen no tiene flujo.

![Flujo y presión en los cinco extremos](../images/es/pipe-network.png)

Utilice la densidad constante solamente, incluyendo para el aire de baja velocidad. Una fuente de fijación `FLOW_ZETA` o para líquidos, `FLOW_KV`. Para tubos rectos, haga clic en la opción FEM antes **OK** para copiar significa presión estática a cada pared interior. Añadir soportes y conexiones en FEM . Repita la transferencia después de los cambios de flujo.

## Patrón a lo largo de un tornillo

Para los ocho cuartos de vuelo incluyendo el Z original, alinear con el eje. En una circular **Patrón**, claro **Círculo completo** y fijar 90° y **Paso axial** 75 mm para un lanzamiento de 300 mm. En un patrón lineal a lo largo de Z, establecer 75 mm espaciamiento y **Rotación por paso** 90°.

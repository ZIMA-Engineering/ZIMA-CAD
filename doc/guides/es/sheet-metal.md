# Chapa metálica

## Antes de empezar

Activar un cuerpo de pieza editable y seleccionar **Chapa metálica** usando los botones del espacio de trabajo. Utilice un modelo de hoja calculado con Flats y Bends autorizados para el siguiente flujo de trabajo de desarrollo.

## Pasos

1. Abrir **Propiedades de chapa…**. Revise el espesor del material y el factor K utilizado por la Parte; confirme los ajustes previstos.
2. Inspeccione el modelo plegado. Confirme las direcciones de curvas y los lados materiales antes de crear el estado desarrollado.
3. Elija **Desplegar**. Mantener todas las regiones elegibles, o permitir **Seleccione las características individuales** y seleccionar las regiones requeridas en el Árbol o la Vista.
4. Confirmación **OK** e inspeccionar la geometría desarrollada. Guardar la parte, luego utilizar la barra de herramientas de Sheet Metal **DXF** comando for its supported flat-pattern export.
5. Uso **Volver a plegar** cuando la historia siguiente necesita el estado plegado de nuevo.

## Qué hacer para comprobar

En un borde seleccionado, elija **Primer final**, **Punto medio del borde** o **Segundo final**. La posición seleccionada se mantiene cyan. Una hoja giratoria adjunta bloquea el plano del croquis, la dirección de rotación y el intercambio lateral. Para una pestaña de transición, seleccione el borde circular. Cambiar el ancho mantiene alineado el extremo elegido. El offset se mide desde el punto medio del arco. Compruébalo después de cambiar el arco padre.

Para un corte de hoja, use **Simétrico** por igual viaje en ambas partes. Limpiarlo para ajustarlo
**Lado 1** y **Lado 2** por separado. Elija ninguna operación en el segundo lado para un corte unilateral.

Unbend y Bend Back son operaciones de historia; las definiciones anteriores permanecen disponibles. Reabrir Propiedades para cambios, o utilizar Undo/Redo para acciones comprometidas.

Verifique las dimensiones desarrolladas contra su proceso de fabricación. Un factor K predeterminado no es una calibración específica para materiales. **Chapa a partir de cuerpo** reconoce las pieles planar/cilíndricas apoyadas; la conversión arbitraria de forma libre está fuera de ese camino de reconocimiento.

Véase [Chapa metálica](../../SHEET_METAL.md), [Estados de hoja](../../SHEET_STATE_DEVELOPMENT.md) y [conversión y DXF](../../SHEET_EXCHANGE.md).

## Variaciones planas para dibujos

Haga clic derecho en cualquier **Desplegar** en el Árbol y elegir **Crear variante plana…**. La Mesa Familiar ordinaria se abre con una nueva fila y el Unbend seleccionado habilitado. Revisar el nombre y confirmar **OK**; **Cancelar** descarta el proyecto. Se conservan las filas existentes. Si el nombre ya se utiliza, se propone un sufijo numérico.

In **Ajustes globales → Hoja de metal**, listo **Sufijo de variante plana**. Por defecto `_flat` productos `bracket_flat` desde `bracket.prtz`. La configuración del proyecto anula el sufijo global. La variante resultante se puede seleccionar como fuente de dibujo a través del flujo ordinario de trabajo de la familia.

La necesidad Unbend no es última. Operaciones posteriores mantienen sus definiciones y estados de supresión y se ejecutan normalmente. Un Bend Back posterior puede doblar el resultado de nuevo; las dependencias rotas siguen siendo errores de cálculo para que el usuario pueda reparar.

![Nombramiento de variante plana en Configuración Global](../images/es/sheet-flat-settings.png)

## Tablas de doblado opcionales

In **Ajustes globales → Hoja de metal**, abierto **Editar tablas de doblado…**. Seleccione o agregue un grupo de material tecnológico, agregue espesores de hoja e ingrese las herramientas verificadas por su taller. Estos grupos son independientes del material físico de la Parte. Cada fila almacena el nombre de muerte, abertura V, radio interior Ri, factor K, rango de ángulo de curva aceptada y fabricante opcional, golpe y nota. El radio exterior es Ri + espesor de la hoja. Un morir solo no determina un K universal. Los grupos suministrados no contienen calibraciones de herramientas inventadas.

Elija una herramienta predeterminada para cada grupo / enfermedad. Permitir las tablas y seleccionar un grupo en Configuración Global para semillas nuevas Partes. **Propiedades de chapa…** establece el predeterminado de la Parte; individual **Pliegue** y **Pliegue por línea** Las propiedades pueden seleccionar otra herramienta compatible. **Valores manuales** mantiene los números actuales editables. Para **Chapa a partir de cuerpo**, sólo se ofrecen herramientas que coincidan con el radio fuente; elegir uno cambia K y la nota de fabricación, preservando al mismo tiempo ese radio.

El editor **OK** guarda el catálogo; su **Cancelar** descarta el proyecto. Los datos de la herramienta asignados también están incrustados en la Parte. Las ediciones posteriores del catálogo no cambian silenciosamente los modelos existentes. En un dibujo, uso **Mostrar/Erase → Símbolos** para mostrar el ángulo de curvatura, Ri, die y V abertura, incluyendo en una variante Unbend. La tabla no calcula la capacidad de prensa, el springback o las colisiones de la máquina.

![Editor de mesa Bending con datos ilustrativos del taller](../images/es/bending-tools.png)

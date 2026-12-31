# Consola AI

Haga clic **AI** en la barra de herramientas principal o tipo `ai` en la consola (Ctrl + Shift +C). Enter envía, Shift + Enter comienza una nueva línea. Verifique primero el borrador y las referencias. El proveedor recibe datos de texto y selección. Audio se queda local. Los escritos se limitan al directorio de trabajo y sus subdirectorios. Los catálogos siguen protegidos.

## Conexión y permisos

Seleccione Codex y un modo de permiso en AI ajustes. Conectar y comprobar el proveedor. Por defecto confirma cada cambio.

## Dictación

Configurar susurros locales y un modelo, luego empezar y dejar de dictar. Editar la transcripción antes de enviar. Grabar para después de 90 segundos.

## Referencias de geometría

En una Parte o Ensamblaje, elija **Punto en 3D**. Haga clic derecho para los candidatos del ciclo y haga clic izquierdo para elegir uno. Repita hasta 16 referencias.

## Cliente externo MCP

Configure su asistente externo para lanzar el local `zima-cad-cli` programa con `--mcp`. Se ejecuta en un espacio de trabajo separado. Para inspeccionar una Parte, añadir `--mcp-document` seguido de su camino. Enable escribe sólo para un proyecto de confianza con `--mcp-write` y `--working-directory` seguido de la ruta del proyecto. Los cambios entonces se ejecutan sin avisos individuales. Los catálogos siguen protegidos.

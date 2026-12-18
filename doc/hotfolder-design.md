# Hotfolder para positivado de negativos: propuesta de integración

Estado: primera versión implementada para pruebas. Este documento conserva el
diseño de referencia; el uso y los detalles concretos de la versión están en
[hotfolder.md](hotfolder.md).

## Flujo acordado

Un programa de captura guarda los RAW en una carpeta elegida. RawTherapee detecta
los archivos nuevos, espera a que estén preparados para su lectura, los positiva
en color o blanco y negro, actualiza la galería y abre automáticamente la última
captura terminada. Esta última opción ha sido confirmada por el usuario.

La primera versión vigilaría una carpeta local, sin subcarpetas. La captura y la
conexión con la cámara seguirían a cargo del programa de tethering. El resultado
del Hotfolder sería un RAW con su revelado guardado en PP3 y una miniatura positiva;
exportar JPEG/TIFF sería una función adicional, no necesaria para este flujo.

## Qué permite reutilizar el código actual

| Área | Código existente | Consecuencia para el diseño |
| --- | --- | --- |
| Galería | `FileCatalog::refreshDirectoryMonitors`, `on_dir_changed`, `reparseDirectory`, `addFile` en `rtgui/filecatalog.cc` | Ya detecta incorporaciones en las carpetas mostradas y carga miniaturas. |
| Miniaturas | `PreviewLoader`, `FileCatalog::previewReady` y `FileBrowser::addEntry_` | Existe una carga asíncrona con publicación en el hilo de interfaz. |
| Autoconversión | Callback `conversionRequested` en `rtgui/toolpanelcoord.cc`; `NegativeLevels::autoPressed` | Prepara el revelado neutro, resuelve el balance RAW y aplica niveles y ajustes automáticos, pero la coordinación depende de controles GTK. |
| Cálculos | `negativeLevelBounds`, `autoNegativeWhiteBalance`, `estimateNegativeBrightness` | La mayor parte del cálculo numérico ya puede utilizarse sin abrir un editor. |
| Procesamiento | `StagedImageProcessor` y `HistogramListener` en `rtengine/rtengine.h` | Puede obtener balance RAW resuelto, histogramas y previsualización fuera del editor visible. |
| Guardado y galería | `Thumbnail::setProcParams`, `updateCache`, `setEditorPreview` | Permite publicar el revelado y refrescar la miniatura existente. |
| Abrir una captura | `FileCatalog::openRequested` y `FilePanel::fileSelected/imageLoaded` | Hay un flujo de apertura asíncrona; debe adaptarse para el seguimiento continuo. |

El monitor del catálogo está ligado a la carpeta que se está mostrando. Además,
`on_dir_changed` vuelve a explorar la carpeta y solicita la miniatura directamente;
no tiene una fase propia de espera, validación y reintento para una transferencia
RAW en curso. Esa capa es necesaria para el Hotfolder.

## Ubicación de la herramienta

Propuesta: un panel **Hotfolder** junto a la galería, accesible también desde el
editor. El servicio pertenecería a la ventana principal y seguiría trabajando al
cambiar de foto o navegar a otra carpeta. Es una configuración de sesión, no un
ajuste de píxeles que deba guardarse dentro del perfil de cada fotografía.

Controles iniciales:

- Carpeta de captura y botón para mostrarla en la galería.
- Modo de autoconversión: **Color** / **Blanco y negro**.
- **Iniciar**, **Pausar** y **Detener**.
- **Seguir última captura**, activado inicialmente: abre la última foto terminada.
  Desactivarlo permite revisar otra imagen mientras continúa la conversión.
- Configuración de positivado de la sesión y **Usar ajustes actuales de positivado**.
- Estado y contadores: esperando escritura, pendientes, positivando, terminadas,
  omitidas y errores; reintento de errores sin ventanas modales por cada archivo.

Al iniciar se registra una instantánea de los archivos que ya están en la carpeta:
se muestran en la galería, pero no se convierten automáticamente. Así, seleccionar
una carpeta con trabajo anterior no vuelve a procesarlo. Procesar archivos previos
podría añadirse posteriormente como una acción explícita.

## Arquitectura propuesta

```mermaid
flowchart LR
    A[Programa de captura] --> B[Carpeta vigilada]
    B --> C[Detección y estabilidad]
    C --> D[Cola de RAW nuevos]
    D --> E[Autoconversión compartida]
    E --> F[Guardar parámetros y miniatura]
    F --> G[Actualizar galería]
    G --> H[Abrir última captura si el seguimiento está activo]
```

### 1. Monitor y cola independientes de la vista

Un nuevo controlador de Hotfolder mantendría el monitor, los candidatos, la cola
y la configuración de sesión. Utilizaría GIO, como el catálogo actual, con eventos
de creación, cambios y entrada/renombrado, más una reconciliación periódica para
recuperar incorporaciones que no se hayan observado por eventos.

No debe interpretarse un evento como prueba de archivo completo. GIO describe
`CHANGES_DONE_HINT` como una indicación probable del fin de una serie de cambios;
los eventos de movimiento también dependen del backend y de sus opciones.
Véanse [los eventos de GIO](https://docs.gtk.org/gio/enum.FileMonitorEvent.html) y
[la señal de cambios](https://docs.gtk.org/gio/signal.FileMonitor.changed.html).

Cada RAW pasaría por una ventana de estabilidad de tamaño y fecha de modificación
(por ejemplo, inicialmente 1–2 segundos configurables), lectura válida con el
decodificador y comprobación de que el archivo no ha cambiado durante el análisis.
Si cambia o falla la lectura, vuelve a espera con reintentos limitados. Esto reduce
el riesgo de leer una transferencia incompleta, pero no certifica por sí solo que
el programa de captura haya terminado: una pausa de escritura puede parecer
estabilidad. La publicación mediante archivo temporal y renombrado final, cuando
el programa de captura lo permita, es la señal preferible; habrá que verificar el
comportamiento con el tethering real del usuario.

Se ignorarían temporales, PP3, XMP y JPEG acompañantes. La extensión serviría de
primer filtro; la carga debería confirmar que se trata de un RAW admitido. Los
eventos repetidos se agruparían por archivo e identidad/huella para evitar trabajos
duplicados. El resultado del propio Hotfolder no debe volver a entrar en la cola.

En la carpeta vigilada, el catálogo debe consultar esta fase de preparación antes
de enviar un RAW nuevo a `PreviewLoader`. De lo contrario, su monitor podría
intentar cargarlo antes que el Hotfolder y dejar un fallo de miniatura sin reintento.
El controlador necesitaría un punto de entrada idempotente al catálogo para publicar
una captura preparada, comprobando carpeta, generación de la vista y duplicados.

Un único trabajo activo es la propuesta inicial: limita memoria y competencia por
CPU con el editor. Las ráfagas quedan pendientes y se procesan por orden de llegada;
la velocidad efectiva debe medirse con RAW reales, sin prometer una latencia fija.
**Pausar** detendría el consumo de la cola, manteniendo la detección. **Detener**
desactivaría la sesión y cancelaría los resultados aún no publicados. Un registro
ligero de sesión conservaría los pendientes y errores para poder reanudarlos
explícitamente tras un cierre, comprobando antes los PP3 ya guardados.

### 2. Compartir la receta de autoconversión

La parte principal sería extraer la preparación y resolución del positivado a
funciones que operen sobre `ProcParams` e histogramas, sin leer ni modificar widgets.
El botón existente y el Hotfolder llamarían a esas mismas funciones.

La receta debe conservar el orden y los resultados actuales:

1. Preparar el revelado para color o blanco y negro y los filtros seleccionados.
2. Resolver el balance RAW automático y capturar su referencia después de resolverlo.
3. Obtener el histograma del área válida, con las transformaciones geométricas.
4. Calcular niveles, balance RGB y brillo nativo, respetando la precisión de los
   controles actuales y la misma resolución de análisis para la comparación.
5. Aplicar el aspecto de escáner seleccionado con su intensidad predeterminada,
   cuando corresponda al primer positivado en color.
6. Guardar los valores de Auto y eliminar los estados transitorios pendientes.

El trabajador utilizaría un `StagedImageProcessor` propio y copiaría los histogramas
recibidos. Los callbacks del motor solo entregarían datos; los cambios de parámetros,
las esperas y la finalización se coordinarían fuera de esos callbacks, evitando
bloquear el hilo de interfaz o esperar al motor desde su propio hilo.

Simular clics sobre el editor visible permitiría un prototipo rápido, pero ligaría
la conversión a cambios de selección, callbacks y ediciones del usuario. La receta
compartida permite convertir en segundo plano y hacer pruebas de equivalencia.
La cola de exportación existente tampoco sustituye esa receta: necesita parámetros
ya resueltos y tiene un flujo orientado a archivos de salida.

### 3. Configuración estable por captura

La sesión tendría sus propias opciones de conversión. **Usar ajustes actuales de
positivado** copiaría las seis casillas automáticas, el porcentaje de borde, el
aspecto seleccionado y los valores de los filtros nativos que se activen.

No copiaría la referencia RAW, los niveles y brillo resueltos de otra foto, ni su
área manual o borde editado localmente. Esos datos pertenecen a cada fotografía.
La orientación de cada captura también debe respetarse. Los valores de la sesión
se tomarían como una instantánea al detectar cada captura, de modo que cambiar el
modo Color/B&N no altere retrospectivamente trabajos ya pendientes.

Las preferencias **Mantener** y **Mantener borde** pueden inicializar esa
configuración, pero no deberían cambiarla silenciosamente durante una sesión.
El aspecto elegido debe quedar explícito en el Hotfolder, porque hoy la selección
del escáner se conserva por foto y no es una preferencia global independiente.

### 4. Publicación y seguimiento

Antes de publicar se comprobaría de nuevo que el RAW y sus parámetros no han
cambiado y que el usuario no ha empezado a editar esa fotografía. Una foto ya
positivada, una edición concurrente o un conflicto de perfil se omitirían y
quedarían identificados en el estado del Hotfolder.

Guardar el PP3 debe tratarse como una operación confirmable: el escritor actual
`ProcParams::write` escribe directamente al destino. Para el Hotfolder propongo
un guardado temporal junto al destino y sustitución final, coordinado con la
publicación en `Thumbnail`, sin modificar preferencias globales para hacerlo.
Un resultado no se marca como terminado si falla la escritura. Si no hay permiso
de guardado, se muestra el error y se conserva el RAW sin marcarlo como convertido.

Después se refresca la miniatura y se abre la captura si **Seguir última captura**
está activo. Una captura antigua que termine tarde tras un reintento nunca debe
desplazar a otra más reciente ya mostrada. La apertura necesita identificar sus
solicitudes para descartar resultados obsoletos. En el modo con pestañas conviene
reutilizar una vista de captura, sin abrir una pestaña por cada disparo ni cerrar
las pestañas de trabajo del usuario.

Cambiar de carpeta en la galería no debe detener el servicio ni insertar imágenes
en una carpeta equivocada. Detener y cerrar la aplicación deben cancelar la sesión
de forma coordinada y descartar callbacks tardíos antes de destruir sus objetos.

## Orden de implementación y validación

1. Extraer la receta y comparar botón/servicio con los mismos RAW, escala y ajustes.
2. Añadir monitor y cola: copia lenta, temporales renombrados, ráfagas, eventos
   duplicados, archivo eliminado y desconexión de carpeta.
3. Publicar perfiles y miniaturas: reapertura, error de escritura y edición
   concurrente; comprobar que los PP3 propios no disparan nuevas conversiones.
4. Añadir panel y seguimiento: pausa/reanudación, última captura, navegación,
   pestañas, cambio de modo y cierre con trabajo activo.
5. Probar la sesión real con el programa de tethering y medir tiempos y memoria.

La primera implementación utiliza `rtengine/negativeconversion.h`, el controlador
`rtgui/hotfolder.cc` y el panel `rtgui/windows/hotfolderpanel.cc`, integrado en una
pestaña arriba del todo en la barra lateral, por encima del navegador de archivos.
El modo **Sin autoconversión** carga e
incorpora RAW normales, respetando sus perfiles y sin ejecutar la receta de
negativos; el modo de cada captura también se conserva al reanudar. Hay pruebas
con DNG sintético de la cola, los conflictos y la integración con la ventana real.
La siguiente evaluación es una sesión de captura con el equipo del usuario.

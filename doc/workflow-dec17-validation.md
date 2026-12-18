# Flujo clásico: rendimiento, protecciones y JPG

Validación del 17 de diciembre de 2026 sobre la **versión 0.19 del motor clásico**, anterior a Negative Therapee Levels Engine V0.20. Los originales RAW y sus perfiles no se han modificado. No se ha intervenido en los motores experimentales de densidad.

## Cambios y uso

- **Autoconversión y comparación:** la referencia neutra del «Antes» se prepara después de 1000 ms de inactividad. Las sucesivas actualizaciones de conversión/WB/autoniveles aplazan ese trabajo. La referencia utiliza un hilo de procesamiento y su recorte oculto respeta ese presupuesto; el editor conserva su presupuesto normal y la misma calidad. Una referencia ya preparada se reutiliza al alternar la vista. Activar explícitamente la comparación inicia su preparación sin esperar al temporizador.
- **Ajustes automáticos:** «Proteger altas luces» y «Proteger sombras» son independientes y están disponibles antes de convertir, también en Hotfolder. Ambas están desactivadas por defecto. «Mantener» y «Marcar todo» incluyen las dos. El control combinado anterior de Niveles sigue sincronizado; muestra estado mixto si sólo se protege un extremo. Los perfiles antiguos con `ProtectAutoLevels` conservan su significado de proteger ambos extremos.
- **Protección tonal:** se utiliza el soporte completo del histograma en el extremo elegido, redondeando hacia fuera; el extremo sin protección mantiene sus percentiles anteriores. Los márgenes comunes RGB y las transiciones suaves de los extremos evitan recortar primero y limitar después. El balance RGB, el autobrillo, la previsualización, las pipetas y la exportación utilizan la misma transferencia. No recupera recorte del sensor y no garantiza que posteriores exposiciones/curvas/look/perfiles de salida extremos no vuelvan a recortar. Las estadísticas siguen respetando el área de autoniveles.
- **Marco activo:** depende de la identidad del documento, diferenciando original y copia virtual. Se mantiene al cambiar de editor y al ocultar/mostrar la tira mediante **Option+B**, sin modificar la selección del navegador. Se vuelve a asignar al recrear miniaturas y se limpia al cerrar el documento. Se reutiliza el color de selección del tema.
- **JPG:** en las opciones de formato aparece **Lado más largo (px)**. **0 conserva el tamaño/configuración de redimensionado actuales**. Un valor positivo utiliza el redimensionado nativo manteniendo proporción y recorte. Si hay un marco, se conserva la composición completa y se escala al tamaño final solicitado. El ajuste es específico de JPG, se recuerda entre sesiones y se conserva en las entradas de cola. No altera los parámetros de edición del documento ni los otros formatos. El tamaño específico del formato se guarda como opción de exportación, no como una nueva herramienta del PP3.
- **Peso estimado:** se comprimen muestras de la previsualización ya disponible con el codificador JPEG real, la calidad y el submuestreo elegidos. El cálculo se realiza en un trabajador, tras un breve aplazamiento, y descarta resultados obsoletos. No revela el RAW al cambiar calidad o dimensiones. Se muestra un intervalo orientativo, no un tamaño garantizado. Sin una previsualización vigente en caché se muestra que la estimación no está disponible, en vez de iniciar un revelado adicional.
- **Cola:** icono Play del juego de iconos existente junto al control de inicio; conserva la acción de la cola.

## Rendimiento medido y límites

Comparación A/B de la política de preparación del «Antes» sobre el mismo motor actual, con copias temporales de **IMG_0159**, ajustes/cachés separados y ejecuciones secuenciales. No es una comparación de dos versiones completas del programa. Los perfiles de conversión resultaron **idénticos** en todas las parejas. No se han reducido resolución, calidad de demosaico ni operaciones fotográficas para obtener estos tiempos.

| Prueba | Preparación inmediata anterior | Preparación aplazada actual |
| --- | ---: | ---: |
| Autoconvertir tras terminar la primera previsualización: mediana, 3 pruebas | 2294 ms | 2234 ms |
| Apertura hasta esa primera previsualización: mediana, mismas pruebas | 6664 ms | 6991 ms |
| Editor disponible para pulsar convertir durante la carga: 2 pruebas | 3114–3205 ms | 3030–3061 ms |
| Conversión pulsada durante la carga: 2 pruebas | 5368–5924 ms | 5821–5969 ms |
| Referencia arrancada durante autoconversión | Sí | No |

**La mejora de tiempo es modesta y no uniforme; estas pruebas no demuestran una aceleración general de la primera apertura ni una conversión instantánea.** Sí verifican la eliminación de la preparación concurrente del «Antes» durante la secuencia medida. La lectura inicial, el revelado y las fases necesarias de conversión siguen teniendo coste. Haría falta más perfilado del trabajo principal para reducir esa latencia adicional; no se ha sustituido por una previsualización de menor calidad.

Con la referencia preparada, la activación del comparador se midió en **1,58 ms** (editor por pestañas) y **1,63 ms** (editor único), usando la pequeña imagen de prueba; no son tiempos de lectura/revelado de un RAW. La primera activación antes de terminar la preparación sigue necesitando esperar a la referencia.

## Exportación y precisión del peso

Doce JPG reales de **IMG_0133 e IMG_0159**, con lados largos de 1000 y 3000 px, calidades 70, 92 y 98 y submuestreo 4:4:4. Con las previsualizaciones guardadas del mismo perfil, el error central observado fue de **−18,71 % a +13,39 %**. Los doce tamaños reales quedaron dentro del intervalo orientativo mostrado. No constituye una garantía para otras imágenes: grano, enfoque, textura de resolución completa, perfil de salida, marcos y metadatos pueden cambiar la compresión.

Durante esta validación se detectó y corrigió una inicialización ausente del formato de píxel de la muestra JPEG. Se añadió una prueba que exige el mismo tamaño comprimido que una imagen de referencia cargada con formato explícito y verifica repetibilidad. Las medidas finales corresponden a esa corrección.

Los JPG reales respetaron las proporciones (665×1000 / 1000×665 y 1996×3000 / 3000×1996). Las pruebas sintéticas cubren horizontal, vertical, cuadrado, giro, recorte, marco y una exportación real desde la cola. También comprueban el perfil ICC incorporado, persistencia de preferencias y actualización al cambiar calidad o lado largo.

## Pruebas ejecutadas

- Compilación Release de GUI y CLI con CMake/Ninja.
- Pruebas matemáticas y pipeline de negativos: inversión, exposición/curvas posteriores, B/N, áreas/bordes, perfiles guardados y salida protegida de 8 y 16 bits.
- **Cinco referencias anteriores a la protección:** todos los píxeles exportados son idénticos con las nuevas protecciones desactivadas.
- Las cuatro combinaciones de luces/sombras: límites, márgenes, sincronización con el control combinado, conservación de preferencias, «Mantener», «Marcar todo» y compatibilidad de PP3 anteriores.
- Histograma protegido con IMG_0133 e IMG_0159: todos los bins ocupados del área analizada quedan dentro de los límites seleccionados.
- Comparador en editor único y por pestañas: referencia neutra, negativo sin invertir, equivalencia espacial a 200 %, zoom/desplazamiento/giro/recorte, edición en vivo, arrastre y liberación, caché y cierre durante carga. Sin cambios en parámetros/historial de exportación.
- Copias virtuales en ambos modos: identidades separadas, persistencia, rotación, marco activo y Option+B, selección conservada, edición independiente y recarga del navegador.
- Autobrillo, botones automáticos bidimensionales y entrega de histogramas/coalescencia/cierre con eventos pendientes.
- Ajustes automáticos y detalle en Hotfolder: copia de valores, persistencia, importación sin conversión y captura/apertura en el editor.
- JPG: dimensiones/proporción/ICC, formato sin tamaño forzado, otros formatos, calidad/tamaño estimado, cierre con estimación pendiente, preferencias y cola.
- Paquete: arranque gráfico con DNG y preferencias temporales; firma local `codesign --verify --deep --strict`, recursos/iconos/traducciones incluidos, UUID del ejecutable igual al de compilación y exportación con el CLI del propio paquete idéntica a la referencia.

Se ejecutaron en **macOS ARM64**. No se ha validado una compilación Windows/Linux en esta máquina. Las pruebas y el arranque gráfico conservan dos avisos anteriores: `gtk_window_add_accel_group` y un icono de histograma a 12 px. No abortaron las pruebas ni la aplicación; no se han modificado en esta tarea. El fallo fatal de cargadores GTK sí se corrigió y se verificó con el paquete real.

## «Conservar rango RAW (experimental)»

Se conserva opcional y desactivado por defecto. Evita limitar prematuramente los valores calculados fuera del rango nominal durante la inversión. Puede ser útil con valores extendidos por transformaciones previas; no recupera información ya saturada en el sensor ni amplía la profundidad del RAW. La prueba confirma resultados idénticos dentro del rango nominal y valores extendidos distintos cuando se activa; por eso muchas fotografías no muestran diferencia visible.

## Archivos principales

| Área | Archivos |
| --- | --- |
| Protección y persistencia | `rtengine/negativelevels.h`, `negativeautobrightness.h`, `negativeconversion.h`, `negativerange.h`, `improcfun.cc`, `procparams.h/.cc`; `rtgui/tools/negativelevels.h/.cc`, `options.h/.cc`, `windows/hotfolderpanel.h/.cc` |
| Preparación de referencia | `rtgui/editorpanel.h/.cc`, `imagearea.h/.cc`, `imagecomparison.h/.cc`; `rtengine/dcrop.cc` |
| Marco activo | `rtgui/thumbbrowserbase.h/.cc`, `thumbbrowserentrybase.h/.cc`, `filebrowser.cc`, `filecatalog.h/.cc`, `windows/rtwindow.cc` |
| JPG | `rtgui/jpegexport.h`, `saveformatpanel.h/.cc`, `saveasdlg.h/.cc`, `thumbnail.h/.cc`, `editorpanel.cc`, `batchqueue.h/.cc`, `batchqueuepanel.h/.cc`, `options.h/.cc`; `rtengine/simpleprocess.cc`, `procparams.h/.cc` |
| Interfaz/idiomas | `rtgui/batchqueuepanel.cc`; `rtdata/languages/default`, `English (US)`, `Espanol (Castellano)`, `Espanol (Latin America)` |
| Pruebas | `tools/run_classic_workflow_tests.py`, `test_autolevel_protection_ui.cc`, `test_autolevel_protection_raw.cc`, `test_negativelevels_pipeline.py`, `test_image_comparison_ui.cc`, `test_virtual_copies_ui.cc`, `test_jpeg_export_ui.cc` |

La validación local guardó las métricas, los registros, el código de los diagnósticos y las muestras JPG en `build/workflow-dec17-validation`. El paquete de prueba se generó en `build/workflow-dec17-release/RawTherapee.app` con firma local. Para repetir las pruebas se puede usar `tools/run_classic_workflow_tests.py` con una compilación de la GUI y el CLI.

La prueba real de arranque encontró además rutas absolutas a otra instalación en `/Applications` y una mezcla de cargadores GTK con bibliotecas de Homebrew. Se corrigió el empaquetado para resolver las 91 imágenes Mach-O dentro del propio paquete y se expanden las rutas de las bases de datos GTK en un directorio temporal privado antes de inicializar la interfaz, sin escribir en la .app firmada. `Info.plist` deja de inyectar rutas de otra instalación. El proceso de arranque se verificó con una imagen temporal y el inventario de bibliotecas cargadas: sólo el paquete actual y el sistema. Python 3 se usa únicamente al construir el paquete, no al ejecutar la aplicación.

Archivos adicionales de esta corrección de empaquetado: `rtgui/pathutils.h/.cc`, `rtgui/main.cc`, `tools/osx/macosx_bundle.sh` y `tools/osx/relocate_bundle.py`. El empaquetador permite crear sólo la .app con `RT_BUNDLE_APP_ONLY=1`; su comportamiento predeterminado sigue incluyendo los archivos de distribución.

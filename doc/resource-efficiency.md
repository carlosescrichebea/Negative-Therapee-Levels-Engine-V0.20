# Revisión de recursos y portabilidad

Revisiones del 19 y 27 de noviembre de 2026. Objetivo: mejorar el uso de CPU, memoria y
disco en Mac, Windows y Linux, y evaluar una futura ruta de GPU. Las pruebas
ejecutadas corresponden al Mac arm64 disponible; no equivalen a validar binarios
Windows, Linux o Mac Intel.

Los resultados de la ampliación del 27 de noviembre figuran al final de este
documento; las mediciones iniciales del día 19 se conservan como referencia.

## Situación del motor

- La compilación local es Release (`-O3`), con OpenMP. Los histogramas de
  previsualización ya reparten filas entre hilos, adaptando su número al tamaño
  de la imagen (`rtengine/previewhistograms.h`). La caché de tablas de negativos
  evita recalcular funciones por píxel cuando sus parámetros no cambian.
- El cargador de miniaturas y su actualizador tienen sendos grupos de trabajo
  dimensionados con `omp_get_num_procs()` (`rtgui/previewloader.cc` y
  `rtgui/thumbimageupdater.cc`). El editor, el exportador y el Hotfolder también
  pueden ejecutar motores que usan OpenMP. Existe una posibilidad de competencia
  por núcleos y ancho de banda; hay que medirla bajo carga simultánea antes de
  limitar hilos. `OMP_NUM_THREADS` no controla esos dos grupos de GLib.
  La [especificación de OpenMP](https://www.openmp.org/wp-content/uploads/OpenMP-API-Specification-5-2.pdf)
  distingue el número de hilos de sus regiones paralelas de otros hilos de la aplicación.
- Hay implementaciones vectorizadas con SSE/AVX y soporte opcional de SIMDe
  (`cmake/Dependencies.cmake`, `rtengine/sleefsseavx.h`, `rtengine/LUT.h`). La
  compilación arm64 actual tiene `WITH_SIMDE=OFF`. Esto permite investigar SIMDe
  para recuperar rutas explícitas de SIMD en ARM; no significa que el compilador
  deje de vectorizar código ordinario. Faltan la dependencia, una compilación
  alternativa y comparaciones de tiempo y precisión; no se ha activado a ciegas.
- `rtengine/improccoordinator.cc` conserva y crea varios buffers RGB/Lab para
  previsualizaciones, herramientas y exportaciones. Un único RGB de tres canales
  `float` ocupa teóricamente 288 MB a 24 MP o 576 MB a 48 MP, sin contar alineación,
  RAW, Lab ni temporales. Son cálculos de almacenamiento, no medidas de RSS.
- No se ha encontrado un backend de cálculo Metal, OpenCL, CUDA o Vulkan en el
  motor y su configuración CMake revisados. La aceleración gráfica de ventanas
  por el sistema no implica que el revelado esté ejecutándose en la GPU.

## Medición reproducible del motor

`python3 tools/run_preview_performance.py`, sin otra tarea intensiva de CPU.
Medianas de 12 iteraciones tras una de calentamiento, datos sintéticos
deterministas, compilación Release arm64 y 10 hilos disponibles.
Resultados completos: [performance-2026-11-19.csv](performance-2026-11-19.csv).

| Operación actual | Tamaño | Hilos | Mediana |
|---|---|---:|---:|
| Histogramas | 4000 × 3000 | 1 | 18,924 ms |
| Histogramas | 4000 × 3000 | 4 | 5,431 ms |
| Histogramas | 4000 × 3000 | 10 | 4,345 ms |
| Negativos, tablas reutilizadas | 1600 × 1000 | 4 | 1,609 ms |
| Negativos, tablas reutilizadas | 4000 × 3000 | 4 | 11,869 ms |

La escalabilidad no es lineal: de cuatro a diez hilos, ese histograma mejora
aproximadamente un 20 % en tiempo, mientras que de uno a cuatro mejora mucho más.
No se extrapola el resultado a demosaico, reducción de ruido o exportación.

El CSV compara también con las implementaciones de referencia anteriores a las
optimizaciones descritas en [editor-performance.md](editor-performance.md).
Esas optimizaciones ya existían: la comparación no es un antes/después de esta
revisión. La primera ejecución de negativos con canales distintos tarda 14,285 ms
a 12 MP frente a 13,623 ms de la referencia; la reutilización posterior tarda
11,869 ms. La caché ayuda durante las repeticiones, pero construirla tiene coste.

Las pruebas comprueban histogramas y píxeles bit a bit, recortes, modos, cambios
de parámetros y lectores simultáneos. Estos tiempos son de operaciones concretas,
no del revelado completo ni de la fluidez total de la interfaz.

## Mejoras aplicadas en esta revisión

En `rtgui/hotfolder.cc`, con C++11 y GLib/GIO, sin dependencias nuevas:

1. **Reposo:** los avisos del sistema solicitan una exploración inmediata. Sin
   novedades ni capturas esperando estabilidad, la reconciliación pasa de cada
   0,5 s a cada 5 s. Las capturas en escritura siguen revisándose cada 0,5 s.
   Sin notificaciones nativas puede haber hasta unos 5 s de detección en reposo.
   Las exploraciones sin cambios ya no generan actualizaciones de interfaz.
2. **Memoria de la cola:** las capturas detectadas con los mismos ajustes
   comparten una instantánea inmutable. Se evitan copias completas de ProcParams
   por cada captura y por cada copia del registro de pendientes. Los trabajos
   terminados liberan esa instantánea; los errores la conservan para reintentar.
   Los metadatos ligeros de los trabajos siguen creciendo con la sesión.
3. **Resultados pendientes:** como máximo hay una conversión decodificada
   esperando confirmación de publicación. Aunque la interfaz retire el resultado,
   el trabajador espera a `complete()` antes de empezar otro. Se evita acumular
   imágenes RAW completas si la interfaz se bloquea o va más despacio. Esto no
   limita la memoria de las fotografías abiertas, exportaciones o cachés del editor.
4. **Disco:** cada perfil inmutable de captura se escribe una vez por sesión,
   en lugar de volver a guardar todos los perfiles pendientes en cada cambio.
   El manifiesto sigue actualizándose y los perfiles terminados se eliminan.
   El formato de sesiones anterior sigue admitido. Un fallo de escritura se
   comunica y se reintenta con espera, evitando un bucle continuo de errores.
5. **Trabajo innecesario:** la primera pasada de análisis ya no copia ni reduce
   una miniatura que la segunda pasada descartará. Se elimina otra copia de
   ProcParams no utilizada y se comprueba la cancelación tras decodificar el RAW.

Estas modificaciones no cambian las fórmulas de positivado ni la calidad elegida
por el usuario. No se asigna un porcentaje global de ahorro de CPU o RAM sin
mediciones sobre RAW reales.

## Carpeta desaparecida, sustituida o inaccesible

La sesión pasa a pausa y conserva la cola si la carpeta no se puede consultar o
leer. No crea otra carpeta ni convierte silenciosamente una que aparezca en su
lugar. Se compara la identidad de directorio de GIO, también antes de publicar y
al reanudar una sesión guardada. Si el sistema de archivos no proporciona una
identidad, se mantienen las comprobaciones de disponibilidad y del propio RAW,
pero no se puede distinguir con la misma garantía una sustitución del directorio.

Para continuar se restaura la carpeta original y se pulsa **Continuar**. Para usar
una carpeta nueva en esa ruta hay que detener e iniciar otra sesión. Si se ha
borrado el RAW, el programa no puede recuperarlo; conservar la cola no conserva
una copia de los originales. La detección ocurre al recibir un aviso o reconciliar
la carpeta; si hay una decodificación activa, la pausa puede reflejarse al acabar
esa operación. Se comprueba de nuevo el archivo antes del guardado.

Se han cubierto explícitamente errores de GLib/GIO, que no derivan de
`std::exception`, en inicio, consulta de carpeta, conversión y registro de sesión.

## GPU: siguiente investigación propuesta

Primero conviene prototipar una cadena corta de operaciones por píxel —inversión,
niveles y curvas— y medirla de extremo a extremo. Hay que incluir carga de datos,
sincronización, lectura del histograma y vuelta al motor CPU. Una operación
aislada rápida puede perder toda la ventaja en esas transferencias.

| Alternativa | Alcance | Trabajo que exige |
|---|---|---|
| Metal | Mac | Backend específico y sincronización; estudiar recursos compartidos en Apple Silicon |
| Vulkan Compute | Windows y Linux; estudiar MoltenVK en Mac | Gestión explícita de buffers, dispositivos, extensiones y sincronización |
| CPU | Todos los sistemas previstos | Conservarla como ruta completa y como referencia de validación |

Son opciones para evaluar, no backends implementados ni una selección definitiva.
La documentación de [Apple sobre Metal Compute](https://developer.apple.com/videos/play/tech-talks/10580/)
explica el uso de memoria compartida y la sincronización en Apple Silicon.
La [muestra de portabilidad de Khronos](https://docs.vulkan.org/samples/latest/samples/extensions/portability/README.html)
describe las comprobaciones de capacidades necesarias con implementaciones como
MoltenVK. No se debe asumir que todas las GPU exponen las mismas funciones.

El prototipo debe arrancar y procesar por CPU si no hay GPU compatible, si falta
memoria o si falla la inicialización. La validación compararía tonos muy oscuros,
altas luces, perfiles ICC, monocromo, valores fuera de rango y diferencias
numéricas/colorimétricas, además de latencia, memoria y consumo bajo carga.

## Prioridad para una siguiente fase

1. Medir editor + galería + Hotfolder + exportación juntos. Registrar latencia de
   interacción y conversión, RSS máximo, hilos activos, CPU y lecturas/escrituras;
   añadir RAW reales de 24/48/100 MP y filtros costosos. A partir de esos datos,
   diseñar un presupuesto común de concurrencia y memoria que favorezca al editor.
2. Auditar el ciclo de vida de los temporales y las invalidaciones de etapas del
   motor. Reutilizar buffers cuando no coexistan sus lectores; no retirar copias
   que protejan operaciones concurrentes. Ensayar procesamiento por bloques en
   etapas con gran memoria temporal, respetando los márgenes de los filtros.
3. Comparar una compilación ARM con SIMDe y estudiar vectorización portátil en
   las etapas dominantes. Verificar diferencias numéricas antes de distribuirla.
4. Ensayar el prototipo GPU anterior y decidir con datos si compensa mantenerlo.

La matriz de validación debe incluir Mac Apple Silicon e Intel, Windows x86-64
con Intel/AMD y gráficos integrados/dedicados, y Linux x86-64/ARM64, con poca y
mucha RAM y sin GPU de cálculo. Medir solo en este Mac no valida esa matriz.

La aplicación local actual es **arm64**, no universal, y su compilación fija
**macOS 15.5** como mínimo. Portar las mejoras del código no genera por sí solo
los instaladores de otros sistemas. Las compilaciones redistribuibles necesitan
dependencias compatibles y una base de instrucciones adecuada; no conviene usar
`-march=native`/`-mcpu=native` para distribuir a máquinas arbitrarias.

## Pruebas

Después de compilar e instalar los recursos:

```sh
python3 tools/run_preview_performance.py
python3 tools/run_preview_performance.py --serial
python3 tools/run_hotfolder_tests.py
```

Los ejecutores reutilizan `compile_commands.json` y objetos de una compilación
Ninja. El de Hotfolder requiere sesión gráfica y permite `--tests resources`,
`core`, `failures`, `ui`, `tabs` y `horizontal`; en Linux se puede ejecutar con Xvfb y señalar
los recursos mediante `--resources`. El ejecutor se ha probado en este Mac;
Windows necesita validar/adaptar la invocación de su compilador y enlazador.

`tools/test_hotfolder_resources.cc` comprueba cero notificaciones de interfaz en
2,2 s de reposo, que los perfiles no se reescriben, la espera de confirmación antes
de decodificar otro RAW, borrado durante el procesamiento, carpeta ausente,
sustitución/restauración, identidad guardada y recuperación de errores al escribir
el registro. Incluye el caso de mover el mismo RAW, sin cambiar su identidad ni
fecha, a otra carpeta situada en la ruta original: se rechaza la publicación.

## Ampliación del 27 de noviembre: limpieza y previsualización

Se buscaron referencias en 741 archivos de fuentes/cabeceras y se revisaron
las rutas del editor, tablas de curvas, historial, miniaturas, Hotfolder,
configuración de compilación y recursos recientes. La compilación completa
abarcó 237 pasos y permitió revisar los avisos del compilador. Además se
ejecutó análisis sintáctico con avisos de miembros, funciones, variables y
código inalcanzable sobre siete unidades de esas rutas. Esto no constituye
una demostración de ausencia de código muerto en todo el proyecto.

Cambios aplicados:

- **Curvas de puntos:** una caché por procesador conserva tablas inmutables
  mientras no cambian sus parámetros. Ajustar Brillo u otra herramienta ya no
  reconstruye las tablas de esas curvas. Los lectores de detalle conservan su
  propia referencia segura durante una sustitución; desactivar la herramienta
  libera la entrada de caché. No se cambia la interpolación ni la aplicación
  de las curvas.
- **Tablas iguales:** los canales con curvas idénticas comparten tabla. Con
  solo la curva general, los datos de tablas pasan de 768 a 256 KiB; con tres
  curvas distintas se conservan tres tablas. Estas cifras excluyen estructuras
  y alineación y no son medidas de RSS. La caché retiene esos datos entre
  actualizaciones para ahorrar CPU; no implica reducir toda la memoria residente.
- **Historial:** las cadenas asignadas por `g_markup_escape_text()` se copiaban
  al modelo sin liberar el bloque original, tanto al añadir una fila como al
  actualizarla. `Glib::Markup::escape_text()` gestiona su memoria. Se conserva
  el escapado de caracteres especiales y el comportamiento de Deshacer/Rehacer.
- **Código sin uso confirmado:** se retiran dos campos privados sin lectores
  (redimensionado y panel ICC), capturas de lambdas innecesarias, declaraciones
  comentadas antiguas en el actualizador de miniaturas, un estilo huérfano y
  una clave de traducción que quedó al retirar las descripciones. No se eliminan
  herramientas, pruebas de regresión ni implementaciones de referencia.
- **Portabilidad:** se igualan declaraciones anticipadas `class`/`struct`
  de tipos ya existentes y se completa el mensaje de un `static_assert` para
  que siga siendo C++11. Desaparecen esos avisos de compatibilidad sin cambiar
  los tipos, algoritmos o parámetros guardados.

### Mediciones y límites

Se compararon los mismos datos en Release arm64, con uno y cuatro hilos,
12 actualizaciones tras calentamiento. El nuevo ejecutor del editor usa una
imagen determinista de 1536 × 1024 y cambia Brillo con las curvas desactivadas,
solo la general o las cuatro activas. Los SHA-256 de la imagen final coinciden
antes/después y entre los dos números de hilos. Datos completos:
[performance-2026-11-27.csv](performance-2026-11-27.csv).

| Actualización del editor, 4 hilos | Antes | Después |
|---|---:|---:|
| Curvas desactivadas | 69,839 ms | 69,550 ms |
| Curva general | 73,044 ms | 72,618 ms |
| Cuatro curvas | 72,651 ms | 71,787 ms |

La mejora del tiempo total es pequeña y estas observaciones no justifican un
porcentaje global de aceleración. La serie de un hilo tiene variabilidad incluso
en el control sin curvas (235,204 a 253,534 ms y un valor atípico en la segunda
ejecución); no se atribuye esa variación al cambio. La medición aislada de
preparación de tablas, dentro del mismo ejecutable y frente a la implementación
de referencia y por lotes de 256 operaciones para evitar ceros por resolución
del reloj, pasa de aproximadamente 0,280 ms a menos de 0,001 ms al reutilizarlas. La primera
construcción o una edición real de la curva siguen necesitando el cálculo.

Las pruebas de tablas comparan los 65536 valores de cada canal, extremos,
no finitos, perfiles malformados, invalidación, liberación y lectores
concurrentes. Las pruebas existentes de histogramas y negativos también
mantienen igualdad exacta de píxeles y recuentos. Se amplía la prueba del historial
para comprobar texto UTF-8 y caracteres escapados al añadir y actualizar filas.

También pasan las diez pruebas seleccionadas de curvas/historial, autobrillo,
balance, Hotfolder (incluidos fallos y recursos) e interfaz en sus tres
disposiciones, y las pruebas CLI de curvas y negativos. En la prueba de
miniaturas con un DNG sintético de 24 MP se conserva la fidelidad: 1,354 s para
el primer revelado y 0,087 ms para una recuperación posterior de caché. El pico
del proceso fue de 1252 MiB. Son comprobaciones de la versión resultante; sin
una medición anterior equivalente no se atribuye a esta revisión una mejora
de miniaturas o una reducción del RSS.

Comandos de reproducción, con los recursos instalados y sin otra tarea
intensiva durante las mediciones:

```sh
python3 tools/run_preview_performance.py
python3 tools/run_preview_performance.py --editor
python3 tools/run_preview_performance.py --serial
python3 tools/run_hotfolder_tests.py --tests point-curves auto-brightness auto-settings raw-wb-rebase core failures resources ui tabs horizontal
python3 tools/run_thumbnail_fidelity.py --large
```

Se conservan las optimizaciones anteriores de miniaturas y Hotfolder; esta
ampliación no cambia su planificación ni aumenta el número de revelados
simultáneos. Los cambios son CPU/C++11 sin dependencias nuevas. No se ha añadido
un backend GPU ni validado ejecutables de Windows o Linux en este Mac.

Quedan avisos antiguos en módulos nativos (arrays de longitud variable,
conversiones de precisión, sobreescrituras sin `override` y otros). No se
cambian automáticamente fórmulas o estructuras de filtros complejos para silenciar
avisos. Las prioridades de presupuesto común de concurrencia, memoria temporal,
SIMD portátil y GPU descritas arriba siguen requiriendo medidas específicas.

# Fluidez al editar fotografías

Esta revisión se centra en el trabajo que se repite al actualizar la fotografía
con los deslizadores. Se han revisado la actualización parcial del motor, el
cálculo de histogramas, la inversión de negativos y la compilación utilizada.
La compilación ya era Release con `-O3` y OpenMP; no se han cambiado las
preferencias del usuario ni reducido la calidad de la previsualización.

## Cambios

- **Histogramas de la previsualización:** croma, luminosidad y RGB se calculan en
  una sola pasada. Cada hilo acumula sus propios contadores y se fusionan al
  terminar, conservando exactamente los límites, los recortes y los conteos.
  El trabajo se reparte por filas, superando el límite anterior de tres tareas
  simultáneas. Los recortes pequeños utilizan menos hilos para limitar su coste.
- **Tablas de inversión y niveles de negativos:** se conservan entre actualizaciones
  mientras los puntos negro/blanco, las gammas efectivas y el modo monocromo no
  cambien. Cada modificación relevante invalida la caché. Los tres canales
  comparten una tabla cuando sus ajustes coinciden. La selección de muestras y
  el perfil de trabajo siguen aplicándose en cada procesamiento.
- La caché pertenece a cada instancia del procesador. Las tablas son inmutables
  mientras se utilizan, para admitir solicitudes simultáneas de previsualización
  y detalle. Su almacenamiento habitual máximo es aproximadamente 1 MiB por
  instancia que haya utilizado la herramienta de negativos.

## Medición

Prueba local en arm64, con 10 hilos disponibles. Mediana de 12 ejecuciones tras
una de calentamiento, con imágenes sintéticas deterministas. Se compara el
código anterior, conservado en `tools/performance_reference.h`, con la nueva
implementación dentro del mismo proceso y compilación Release.

| Etapa medida | Tamaño | Hilos | Antes | Después |
|---|---|---:|---:|---:|
| Histogramas | 1920 × 1280 | 10 | 3,461 ms | 0,966 ms |
| Histogramas | 4000 × 3000 | 10 | 15,420 ms | 4,533 ms |
| Negativos, tablas reutilizables | 1600 × 1000 | 4 | 3,839 ms | 1,468 ms |
| Negativos, tablas reutilizables | 4000 × 3000 | 4 | 13,728 ms | 11,270 ms |
| Negativos, primera ejecución y canales iguales | 1600 × 1000 | 4 | 3,861 ms | 2,208 ms |

Son tiempos de **etapas concretas**, no de la actualización completa ni una
promesa de FPS. El beneficio total depende de los módulos activos, el RAW, el
zoom y el equipo. Cambiar una gamma o un extremo obliga a reconstruir la tabla;
la primera ejecución con canales distintos no muestra una mejora significativa.

## Reproducción y comprobaciones

Después de compilar y preparar los recursos en `build/Release`:

```sh
python3 tools/run_preview_performance.py
python3 tools/run_preview_performance.py --serial
python3 tools/test_negativelevels_pipeline.py build/rtgui/rawtherapee-cli
```

El primer comando requiere una compilación CMake con Ninja y
`compile_commands.json`; reutiliza sus argumentos y objetos del programa.
`--serial` comprueba la ruta del histograma sin OpenMP y procesa negativos con
un único hilo. Conviene medir sin otras tareas intensivas de CPU.

Las pruebas comparan todos los contadores, el total de muestras, recortes
completos, parciales, de un píxel y vacíos. En negativos comparan los píxeles
bit a bit y los histogramas, modificando cada ajuste de la caché, el modo
monocromo, el perfil de trabajo, el área, la activación y valores no finitos.
También comprueban lectores simultáneos. La prueba CLI verifica la inversión,
los ajustes posteriores y los perfiles guardados. La prueba de interfaz
`tools/test_negative_raw_wb_ui.cc` mantiene la cobertura de los controles RAW,
las referencias automáticas/manuales y los restablecimientos individuales.

## Miniaturas fieles al revelado

La galería conserva una previsualización generada por el mismo procesador del
editor. Se guarda en la caché, junto con los parámetros y las firmas del archivo
y de los perfiles de color. Los ajustes visuales invalidan la imagen anterior;
las estrellas y las etiquetas no obligan a revelar de nuevo. El resultado de una
actualización antigua nunca sustituye a uno de la edición actual, y una imagen
rápida tampoco sustituye a una previsualización fiel de la misma edición.

Si falta esta caché, se muestra provisionalmente la miniatura rápida y se
desarrollan las fotografías editadas visibles en segundo plano, de una en una y
con un máximo de dos hilos OpenMP. Se respeta la preferencia de utilizar el JPEG
de cámara para fotos sin editar. No hace falta abrirlas en el editor. Si la foto ya
está abierta, se reutiliza su previsualización; Hotfolder también guarda la que
ya ha generado. Cambiar de carpeta cancela los trabajos pendientes. La caché
persistente se elimina con los mecanismos habituales de limpieza y límite de
entradas del programa. No se crean perfiles junto a fotografías sin editar.

El coste inicial no es despreciable: todavía hay que decodificar el RAW y
ejecutar el revelado. Medición local en macOS arm64, Release, con un DNG sintético
de 6000 × 4000 píxeles, sin otras tareas intensivas:

| Medida | Resultado |
|---|---:|
| Miniatura inicial convencional | 230 ms |
| Primera previsualización fiel | 1269 ms |
| Lectura posterior de la caché fiel | 2,6 ms |
| Pico de memoria del proceso antes / después del primer revelado | 426 / 1386 MiB |
| Caché adicional de esta imagen, PNG y parámetros | 150 KiB |

El pico corresponde al proceso completo, no a memoria permanente por miniatura.
La imagen generada en segundo plano tiene como máximo 960 píxeles de lado. No se
retiene una copia completa por cada foto de una carpeta: las imágenes recientes
comparten una caché LRU, con un presupuesto de 24 MiB para píxeles y estimaciones
del tamaño de los parámetros, y un máximo de 64 entradas. Los tiempos, la
compresión y la memoria dependen del RAW, los módulos activos y el equipo; no se
han medido Windows ni Linux. La vista reducida utiliza el mismo motor y
parámetros, pero no pretende comparar píxeles con una exportación a resolución
completa.

### Navegación y reutilización

La revisión de fluidez evita programar otro revelado cuando ya se ha recibido
una miniatura fiel de los ajustes actuales. Cancela el trabajo al salir de la
vista y reactiva una imagen si vuelve a entrar mientras se cancela su trabajo
anterior. La caché en memoria evita repetir la lectura del perfil y la
descompresión PNG; se validan igualmente archivo, ajustes, perfiles de color y
las firmas de los dos archivos de caché, incluyendo eliminaciones y corrupción.

Las entregas del editor se agrupan: solo se conserva la más reciente. Al guardar
o cambiar de foto se entrega la última previsualización terminada antes de
guardar el perfil y la miniatura, aunque su callback de interfaz todavía esté
pendiente. Así se aprovecha ese revelado al volver al navegador.
Las guías de recorte se dibujan con los datos que acompañan a los píxeles de la
miniatura, sin esperar al mutex de un revelado en curso para consultar el perfil.

Comparación local con el mismo DNG sintético de 24 MP y el mismo ejecutable de
pruebas, antes/después de esta revisión, sin otras tareas intensivas de CPU:

| Operación | Antes | Después |
|---|---:|---:|
| Recuperar y escalar una miniatura reciente | 2,68 ms | 0,57 ms |
| 50 recuperaciones y escalados consecutivos | 116,8 ms | 25,6 ms |
| 30 reaperturas de la entrada y recuperación de su miniatura | 75,6 ms | 22,3 ms |

Son medidas de reutilización de una imagen, no del tiempo de cargar una carpeta
completa ni una promesa de FPS. La primera generación sin caché sigue necesitando
decodificar y revelar el RAW; esta revisión evita repetirla al navegar y evita
que fotos sin editar consuman la cola si se ha elegido usar el JPEG de cámara.

### Miniaturas preparadas para la pantalla

Se conserva una versión de pantalla `.preview.view.png` con la altura en píxeles
que realmente solicita la interfaz. No se deduce del tamaño nominal del
deslizador: los botones y márgenes lo reducen, y la escala de pantalla vuelve a
modificarlo. Por ejemplo, un tamaño nominal de 160 puede pedir 132 o 264 píxeles.
Las versiones fijas de 160/320 de la revisión anterior no cubrían ese caso.

La versión de pantalla es un PNG sin pérdida, escalado directamente desde el
revelado fiel, sin omitir ajustes. Se prepara al guardar si ya se conoce la
altura solicitada, también cuando la foto venía de la ruta del JPEG de cámara.
Si cambia el tamaño se obtiene de la previsualización completa, sin volver a
interpretar el RAW. Comparte la validación de parámetros, archivo fuente y
perfiles de color; si falta o está corrupta se recupera desde la versión
completa. El borrado, límite de caché y cambio de nombre incluyen esta imagen y
las versiones antiguas de 160/320.

Para construir el catálogo de una foto ya cacheada se leen las
dimensiones de la cabecera de la miniatura intermedia. El bitmap, histograma y
perfil de cámara se cargan solo si llegan a necesitarse, evitando una segunda
preparación de la imagen antes de leer la miniatura final. Los multiplicadores
de balance de blancos siguen disponibles en los metadatos de caché.

### Corrección de la carga de RAW sin editar

La entrega asíncrona podía rechazar su propia miniatura. La copia de parámetros
tenía el balance de blancos de cámara sin resolver (`-1`), y la lectura de la
miniatura volvía a resolver los valores (5535 K en la prueba). La comprobación
de vigencia detectaba una diferencia y descartaba los píxeles. Ahora cargar el
bitmap no modifica los parámetros capturados por el trabajo. La prueba que
reproducía ese rechazo pasa, conservando el control frente a ediciones nuevas.

Las entregas de píxeles utilizan prioridad de interfaz superior a las altas de
metadatos. Así no tienen que esperar a que se inserte el resto de una carpeta.
Solo se solicitan píxeles para entradas visibles; el desplazamiento solicita las
que entran en la vista. Se elimina además la doble solicitud que se producía al
redimensionar una entrada.

Primero se intenta la caché o la miniatura convencional. Solo se programa el
revelado adicional si el resultado necesita mejorarse. Un RAW sin editar, con
la preferencia de JPEG de cámara activada, utiliza esa ruta sin consultar ni
generar las previsualizaciones de revelado. Las pruebas comprueban una carpeta
sin caché inicial y nuevas aperturas, sin crear perfiles PP3 ni previsualizaciones
de revelado para esas fotos; después verifican el paso de una de ellas a
positivado y el guardado con su altura de pantalla real.

### Indicador de ajustes pendientes en las miniaturas

Mientras una miniatura espera los píxeles de sus ajustes actuales se dibuja una
capa gris translúcida sobre el área de imagen y una rueda animada de doce
segmentos en distintos tonos de gris. La
vista provisional continúa marcada hasta recibir la previsualización fiel.
En fotos sin editar que utilizan el JPEG de cámara basta la llegada de esa
miniatura. Los nombres y controles situados fuera de la imagen no se cubren.

La rueda indica actividad, sin un porcentaje ficticio entre las distintas
etapas del revelado. Se pinta sobre la superficie ya preparada, sin regenerar
los píxeles ni invalidar su caché. Un único temporizador por navegador actualiza
la animación cada 80 ms, solo si hay miniaturas visibles cargando; se desconecta
al terminar, ocultar o destruir el navegador. Los resultados o errores de una
edición anterior no quitan la indicación de una edición nueva. Un fallo real
termina la animación en lugar de mantenerla indefinidamente.

Las fotos abiertas en el editor quedan excluidas de esa indicación: ni rueda
ni sombreado mientras se trabaja con ellas, aunque sus ajustes o su renderizado
estén pendientes. Se conserva la actualización normal de sus miniaturas.

La prueba de interfaz compara las vistas sombreada y lista, verifica que el
indicador permanece con entregas antiguas y comprueba finalización, error y
recuperación con una actualización posterior.
También verifica que una foto abierta en el editor no se sombrea al cambiar
sus ajustes, y que el indicador vuelve a estar disponible al cerrarla.

La prueba `--gallery` prepara 24 negativos sintéticos de 24 MP con sus perfiles y
previsualizaciones, e inicia procesos independientes con la caché en memoria
vacía. Desde un navegador ya abierto, las ocho miniaturas visibles quedaron
listas en 78,3 / 93,0 / 85,1 ms. Incluye construir el catálogo de 24 fotos y
mostrar las visibles. El arranque completo de la aplicación fue de
1285–1595 ms; esa inicialización no se elimina preparando las miniaturas.

Estas cifras corresponden a imágenes **ya preparadas**. Una foto antigua sin
previsualización fiel, un RAW nuevo o ajustes visuales diferentes necesitan un
primer cálculo. Ese coste no desaparece; la lectura directa evita repetirlo al
navegar. Las nuevas conversiones del editor y Hotfolder guardan la miniatura
como parte de su flujo habitual.

```sh
python3 tools/run_thumbnail_fidelity.py
python3 tools/run_thumbnail_fidelity.py --large
python3 tools/run_thumbnail_fidelity.py --gallery
python3 tools/run_thumbnail_fidelity.py --gallery --untouched
python3 tools/run_hotfolder_tests.py --tests core failures resources ui tabs horizontal
```

La primera prueba compara color, niveles, brillo y aspecto de escáner con el
procesador compartido. Comprueba la recuperación desde otro proceso, cambios de
ajustes y perfil de monitor, archivos modificados, cachés corruptas, cancelación,
ausencia de cambios en los RAW/perfiles y propiedad de los datos de recorte.
También verifica guardar la última entrega pendiente del editor sin reproducir
después callbacks de miniaturas anteriores.
Las versiones de pantalla se comparan píxel a píxel con el escalado directo,
y se comprueba la recuperación cuando se corrompe una de ellas.
Las pruebas de interfaz comprueban además entregas fuera de orden y que una
miniatura rápida tardía no sobrescriba la fiel.

# Mejoras de NegPy aplicables al positivado de negativos

Revisión: 13 de noviembre de 2026. NegPy examinado en el commit
[`dbc66ba2f51b46fd4eae2ba04b26e087724c532f`](https://github.com/marcinz606/NegPy/tree/dbc66ba2f51b46fd4eae2ba04b26e087724c532f).
Comparación con el código local, incluidas nuestras ampliaciones. Investigación
estática: no se ha ejecutado NegPy ni comparado la calidad con negativos reales.
No se modifica el motor ni la interfaz con esta revisión.

## Conclusión

Sí hay mejoras aprovechables. Priorizaría un cálculo automático del color basado
en muestras neutras y una medición más robusta. Después, referencias de color
compartidas entre fotogramas. La inversión por densidad y las matrices de
separación de tintes merecen un prototipo independiente, con calibración y
comparación visual antes de incorporarlas como opción estable.

## Qué tenemos ya

- `rtengine/improcfun.cc`, `NegativeLevelsLUT` y `negativeLevelsProcess`:
  inversión mediante curva RGB, niveles por canal y LUT compartidas. La curva
  se define en coordenadas con gamma sRGB; no es simplemente `1 - RAW`.
- `rtengine/negativelevels.h`: Auto por percentiles con descarte del 0,1 % por
  extremo, pipetas y balance automático que iguala las medias del positivo
  ajustando las gammas. Este último supone una escena de promedio neutro.
- `rtgui/tools/negativelevels.cc`: área de análisis, borde, autoconversión,
  controles RGB/globales, historial y persistencia PP3.
- `rtengine/filmnegativeproc.cc`, `doProcess`: inversión nativa por canal
  `salida = multiplicador * entrada^(-exponente)`, con referencias y exponentes.
  No confundirla con nuestro panel de inversión y niveles.
- `rtengine/filmnegativelevels.h`: autoniveles nativos de luminosidad que
  conservan las proporciones RGB mediante una ganancia común.
- `rtengine/rawimagesource.cc`: corrección flat field existente. Antes de añadir
  otra corrección de iluminación conviene comprobar si cubre el equipo de captura.

## Mejoras propuestas, por orden

### 1. Balance automático con muestras neutras y confianza

NegPy `negpy/features/exposure/normalization.py`:
`measure_neutral_axis_from_log`; núcleo en `negpy_core/src/meter.rs`,
`neutral_axis`. Selecciona muestras de baja cromaticidad en bandas de sombras,
medios y luces, refina la selección en dos pasadas y calcula una confianza.
Puede excluir sectores de color asociados a cielo y vegetación.
`effective_cast_strength` en `exposure/logic.py` modula la fuerza por confianza.

Ventaja esperada: reducir correcciones erróneas en escenas dominadas por verde,
azul u otro color. Puede estimar dominantes distintas según la zona tonal.
No garantiza reconocer un gris real; la selección sigue siendo heurística.

Integración: añadir un método opcional al balance automático de nuestro panel.
Para una primera versión, resolver solo los medios con los controles actuales;
corregir el cruce de dominantes entre sombras y luces exige un ajuste adicional
o una resolución conjunta de extremos y medios. Adaptar las bandas al espacio
de nuestro positivo: las constantes de NegPy no se deben copiar sin validar.

Requisito técnico: nuestros tres histogramas marginales han perdido la relación
entre R, G y B de cada píxel. No bastan para seleccionar muestras neutras.
Hace falta una cuadrícula de tripletas RGB procedente del motor, con área,
geometría y descarte de resultados obsoletos equivalentes a los actuales.

Pruebas: escenas con grandes regiones verdes/azules, carta gris, iluminación
cálida intencional, ausencia de neutros, recorte por canal y repetibilidad.

### 2. Medición robusta y extremos RGB del mismo conjunto de píxeles

`_block_median_grid` y `prefilter_log_grid` en `exposure/normalization.py`
prefiltran con medianas por bloques sobre una cuadrícula de tamaño objetivo.
Esto reduce la influencia del polvo y de puntos brillantes aislados; la
estabilidad entre resoluciones debe medirse, no darse por exacta.

`_same_pixel_color_floor_refs`, implementado en `negpy_core/src/bounds.rs`,
selecciona el extremo denso de baja cromaticidad a partir de un conjunto común
de píxeles. Así evita que los percentiles independientes de cada canal midan
objetos distintos y los interpreten como una dominante de película. Vuelve
al método de percentiles cuando no encuentra referencias suficientes.

Integración: compartir la cuadrícula RGB con la propuesta anterior; mantener
el Auto actual como alternativa. La medición se puede adaptar sin sustituir
de entrada la inversión. Verificar polvo, reflejos, texturas finas, imágenes
uniformes, resolución de vista previa, detalle y exportación.

### 3. Color coherente entre fotografías de un carrete

`pool_frame_bounds`, `mix_luma_color_bounds`, `pool_neutral_axis` y
`resolve_bounds_detailed` en `exposure/normalization.py` separan las referencias
tonales de las cromáticas y permiten combinar una referencia compartida de
color con una medición individual de luminosidad. El agrupamiento incluye
rechazo de fotogramas atípicos; también hay agrupación por iluminación.

Ventaja: evitar saltos cromáticos al cambiar la composición entre fotogramas.
Copiar todos los niveles a todas las fotos también copiaría su contraste.

Integración: empezar por guardar y aplicar una calibración de color común a
las fotos seleccionadas. El análisis automático conjunto necesita habilitar
un flujo por lotes que nuestro panel todavía mantiene desactivado. Guardar los
valores efectivos en los PP3 para que el resultado no dependa de otros archivos.
Separar grupos con distinta iluminación, película o configuración de captura.

### 4. Modo opcional de densidad logarítmica y separación de tintes

`NormalizationProcessor` en `exposure/processor.py` aplica `log10` a la entrada
lineal, la matriz de separación, la medición de límites y la normalización.
`negpy_core/src/analysis.rs` contiene `log_density_open`, `unmix_log` y
`normalize_log_image`. El código usa `log10(T)`; la densidad física convencional
es `D = -log10(T)`. Mantener consistente el signo en límites y curvas.

NegPy conserva valores fuera del intervalo normalizado hasta su curva posterior.
Nuestro panel limita valores antes de invertir y en los niveles. Reemplazarlo
alteraría el aspecto de los PP3 existentes: cualquier experimento debe ser un
modo nuevo cuyo valor predeterminado conserve el resultado actual.

La inversión nativa de RawTherapee ya equivale a una transformación afín por
canal en logaritmos: `log(salida) = log(k) - e * log(entrada)`. La novedad de
NegPy es el conjunto de medición, mezcla entre canales y curva de salida;
añadir un logaritmo por sí solo no garantiza una mejora.

La matriz de crosstalk mezcla densidades antes de los límites y de la curva.
`resolve_crosstalk_matrix` mezcla identidad y matriz por intensidad y normaliza
las filas. Conservar grises iguales no implica neutralizar una base naranja.
Un mezclador RGB después del positivado no realiza la misma operación.

Integración: definir el espacio de entrada y calibrar allí. Nuestra herramienta
opera en el espacio de trabajo; no se pueden trasladar sin más matrices medidas
en canales de cámara o de escáner. Una matriz no separable exige un paso que
lea los tres canales, además de las LUT actuales independientes.

Los perfiles incluidos por NegPy están identificados como aproximaciones de
fichas espectrales, no mediciones universales de película. Su utilidad depende
de luz, sensor y configuración; algunos se apoyan en hipótesis sobre otros
tintes. Para un primer prototipo usar identidad y una matriz propia medida con
carta, no presentar la galería como perfiles exactos por marca de película.

Referencia: [CROSSTALK.md del commit revisado](https://github.com/marcinz606/NegPy/blob/dbc66ba2f51b46fd4eae2ba04b26e087724c532f/docs/CROSSTALK.md).

## Licencias y alcance de un port

NegPy declara GPL-3.0 en `pyproject.toml` e incluye GPLv3 en `LICENSE`.
Nuestros archivos examinados declaran GPL-3.0-or-later. Hay una base de licencia
común para estudiar un port, pero cada fragmento y recurso incorporado necesita
conservar su procedencia, avisos y condiciones aplicables.

Revisar [NOTICE.md](https://github.com/marcinz606/NegPy/blob/dbc66ba2f51b46fd4eae2ba04b26e087724c532f/NOTICE.md): identifica contribuciones MIT, Apache y datos CC BY-SA, además de
LUT derivadas de perfiles y tablas de Fujifilm. No asumir que todos los datos
tienen la misma procedencia que el código. Pospondría importar esas LUT y
simulaciones de papel: no son necesarias para las primeras mejoras propuestas.

El proyecto combina Python, núcleo Rust y shaders WGSL. Recomiendo portar las
rutinas escogidas a C++ y reutilizar nuestra infraestructura; incorporar Python,
Rust o el motor GPU completo no es necesario para estos algoritmos.

## Primer trabajo concreto recomendado

Implementar como opción un balance automático basado en muestras de baja
cromaticidad, con cuadrícula RGB robusta y rechazo cuando falten referencias.
Conservar el método actual, las pipetas y los PP3 existentes. Comparar ambos
métodos con un conjunto de negativos reales antes de cambiar valores por defecto.

La validación debe cubrir neutralidad y conservación tonal en imágenes de
referencia, escenas sin neutros, repetición sin acumulación, geometría, historial,
PP3 y coherencia entre vista previa, detalle, miniaturas y exportación. Los tests
de NegPy (`test_neutral_axis_estimator.py`, `test_same_pixel_bounds.py`,
`test_robust_bounds.py`, `test_lock_bounds.py`, `test_normalization_unclamped.py`)
sirven para estudiar casos, pero no se han ejecutado en esta revisión.

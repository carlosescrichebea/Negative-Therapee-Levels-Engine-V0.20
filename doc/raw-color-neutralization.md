# Color del positivo experimental

2 de diciembre de 2026.

En el panel de positivado, dentro de **Color y acabado**, el desplegable
**Color del positivo (experimental)** permite activar el tratamiento y regular
intensidades independientes: neutralización 50, compresión de color 15 y
corrección de piel 50:

- **Reducir dominantes:** estima una desviación residual en muestras cercanas al
  neutro y la reduce principalmente en los tonos medios.
- **Comprimir colores intensos:** reduce suavemente la separación cromática en
  coordenadas normalizadas del positivo, protegiendo colores débiles y extremos
  tonales.
- **Naturalizar pieles:** un check propio, inicialmente desactivado, y un
  deslizador **Corrección de piel**. Su detección es cromática, no reconoce caras.

## Inicio de una conversión

El check **Corrección del positivo** de **Ajustes automáticos**, desmarcado por
defecto, determina cómo empiezan los botones **Invertir** y **Autoconvertir**:

- Marcado: activa la corrección con neutralización a 50 y compresión a 15.
- Desmarcado: empieza con la corrección desactivada y conserva las intensidades
  almacenadas para que puedan usarse al activarla manualmente después.

En ambos casos **Naturalizar pieles** empieza desactivado. El check de
**Activar corrección del positivo** que está dentro del módulo sigue actuando
directamente sobre la foto abierta. Cambiar la selección de Ajustes automáticos
no activa ni desactiva ese tratamiento de inmediato: afecta a la siguiente
pulsación de inversión, no a los autoniveles de una foto ya convertida.

**Marcar todo** incluye esta opción y **Mantener** puede recordarla para la
siguiente foto sin convertir. Los perfiles de fotos ya convertidas conservan
su propia selección. Hotfolder incluye el mismo check, lo guarda en su perfil
de configuración y lo copia con **Usar ajustes actuales de positivado**.
El modo de importar sin convertir conserva su comportamiento. En B/N el
tratamiento cromático no actúa.

Esta inicialización sucede al pulsar los botones de conversión. Abrir una foto,
cargar un perfil o recorrer el historial conserva los ajustes guardados, sin
reactivar una corrección que el usuario hubiera desactivado. Una nueva pulsación
de conversión vuelve a establecer el punto de partida elegido por ese check.

La opción **Adaptar a la escena** se ha retirado junto con sus límites y su
atenuación adicional. Los deslizadores vuelven a tener su respuesta completa.
La clave obsoleta `Adaptive`, aunque figure como `true` en un perfil anterior,
se ignora al cargar y no se escribe al guardar. Las miniaturas del tratamiento
de color se regeneran para descartar resultados del modo retirado.

## Posición en el revelado

El orden en la herramienta de inversión y niveles RGB es:

**Revelado RAW y perfil de cámara → inversión → corrección del positivo →
medición de autoniveles/balance RGB/autobrillo → niveles RGB y ajustes posteriores.**

`RawImageSource::getImage()` vuelve a entregar sus píxeles originales, sin este
tratamiento. `ImProcFunctions::negativeLevelsProcess()` conserva la ruta combinada
de inversión y niveles cuando el experimento está desactivado o ninguna de las
correcciones tiene intensidad efectiva. Cuando está activo, separa la inversión, procesa RGB positivo en las
coordenadas codificadas usadas por niveles, mide el histograma corregido y aplica
después los niveles y el aspecto de escáner. Los automatismos se resuelven desde
ese histograma. La pipeta de niveles también muestrea el positivo corregido.

La operación pertenece al positivado en color. Con la inversión desactivada queda
preseleccionada, y el modo B/N conserva su procesamiento habitual.

## Conservar rango RAW (experimental)

La sección **Positivado** incluye este check independiente de la activación de la
corrección del positivo. Está desactivado por defecto para comparar con las
ediciones existentes. Se guarda como `[Negative Levels] PreserveRange`, forma
parte del historial y los perfiles parciales, y se conserva al autoconvertir.
Para Hotfolder se transmite con **Usar ajustes actuales de positivado**.

La ruta tradicional acota la entrada de la inversión a 0…65535. La experimental
mantiene la tabla y los resultados originales para valores nominales y extiende
la transferencia a valores negativos y superiores al blanco mediante funciones
con signo. Sigue la estructura de [bg-sRGB descrita por el ICC](https://registry.color.org/rgb-registry/bgsrgb),
usando los coeficientes de la curva existente de RawTherapee. En coordenadas
codificadas, la inversión extendida es `1 − codificar(entrada lineal)`.

La corrección del positivo recibe esos valores sin haberlos acotado a 0…1. Sus
percentiles pueden incluir muestras fuera de rango y sus límites de corrección
permiten desplazar los valores hacia el interior sin recortarlos ni empujarlos
más allá de su extremo original. Pieles conserva sus comprobaciones de gamut.
En B/N se mezclan los positivos lineales extendidos antes de los niveles comunes.

Con los extremos de entrada abiertos (negro 0 y blanco 1), niveles continúa su
curva fuera del intervalo nominal. Los valores conservados pueden volver a ser
visibles mediante la corrección cromática o el ajuste de los puntos de salida.
En este modo, los puntos de salida anclan el 0 y el 1 nominales; los valores
extendidos pueden rebasarlos. Los negros/blancos de entrada movidos
deliberadamente mantienen su recorte intencionado. El aspecto Frontier continúa
aplicando su delta acotada y conserva el residuo fuera de gamut.

El histograma sigue teniendo 4096 posiciones nominales; sus extremos acumulan
los valores que quedan fuera. Este límite de representación no recorta los
píxeles flotantes, pero los autoniveles continúan eligiendo extremos dentro de
0…1. La pipeta puede rechazar una muestra cuyo positivo corregido siga fuera
del rango que admiten los manejadores. Al cambiar el check hay que recalcular
Autoniveles para actualizar los ajustes automáticos ya aplicados.

La mejora afecta a nuestra etapa de inversión y niveles: no recupera recortes
del sensor, del balance/perfil u otras etapas anteriores, ni garantiza que todos
los módulos posteriores mantengan rango extendido. La exportación y sus ajustes
pueden seguir limitando la salida. Los cálculos conservan coma flotante de 32
bits; únicamente los extremos numéricos irrepresentables se limitan al tipo.

La validación incluye inversión monotónica fuera del rango, continuidad con la
curva nominal, identidad de los píxeles nominales, recuperación de diferencias
antes colapsadas, compresión/pieles/Frontier, B/N, extremos finitos, editor real
con TIFF flotante, deshacer/rehacer, PP3 completos/parciales y Hotfolder.

La comparación de exportación está en `build/extended-range-comparison/`.
Con los ajustes actuales de `IMG_0142.CR2`, activar el modo produce los mismos
píxeles exportados. En la imagen flotante controlada sí modifica las zonas de
prueba: 1,5625 % de píxeles distintos y hasta 19 unidades por canal en 8 bits.
La mejora debe evaluarse donde existan valores recuperables, no por una
intensidad visual uniforme en todas las fotos.

Por compatibilidad con la primera versión, los controles se siguen guardando en
`[RAW Color Neutralization]`; su ubicación en el archivo no define la etapa de
procesado. La copia selectiva los muestra en el grupo de color. Los perfiles
antiguos conservan sus intensidades, activación y opción de pieles. La nueva clave
`[Negative Levels] AutoPositiveColor` es falsa si falta; la preferencia de
Mantener se guarda como `GUI/NegativeLevelsRememberedPositiveColor`. Hotfolder
guarda la selección con su configuración y la respeta al autoconvertir.

## Naturalizar pieles

Se ejecuta después de reducir dominantes y comprimir colores, todavía antes del
histograma usado por los automatismos y antes del aspecto de escáner. Puede
trabajar por sí solo, dejando los otros dos deslizadores a cero. El check general
**Activar corrección del positivo** debe estar activo.

Usa las mismas referencias provisionales de cada canal. Convierte el positivo
normalizado a CIELAB con la matriz D50 del perfil de trabajo actual. Aplica una
probabilidad suave en función del matiz, cromaticidad y luminosidad, con
transiciones que protegen grises, colores muy intensos y extremos tonales.
El tratamiento cromático de piel también forma parte de las herramientas
existentes de RawTherapee; véase [Vibrance en RawPedia](https://rawpedia.rawtherapee.com/Vibrance).
Las bandas y la intensidad de este experimento son heurísticas propias.

Conserva una franja de matices entre 0,65 y 1,25 radianes en LCh, en lugar de
llevar todas las pieles a un único tono. Acerca parcialmente los candidatos
exteriores a la franja, como máximo un 80 % ponderado por la probabilidad y el
deslizador hasta intensidad 100. Suaviza también la cromaticidad superior a 38,
de forma limitada.
Conserva L* del positivo normalizado, y usa una mezcla común en RGB lineal para
respetar el gamut sin recortar canales por separado. Los niveles posteriores
pueden modificar la luminosidad y el color finalmente visibles.

El deslizador admite ahora **0…150**, con el mismo valor inicial 50. De 0 a 100
conserva exactamente la máscara y la respuesta anteriores. El tramo 100…150
amplía gradualmente la detección mediante una transición suave entre la máscara
original y otra algo más amplia en matiz, cromaticidad y luminosidad:

- Matiz: soporte de −0,30 a 1,90 radianes, con zona central de mayor confianza
  entre 0,20 y 1,50; la franja de destino continúa siendo 0,65…1,25.
- Cromaticidad: entrada suave de 2,5 a 9 y salida suave de 52 a 78.
- Luminosidad: entrada de L* 2 a 10 y salida de 94 a 100.

A intensidad 150, el desplazamiento puede alcanzar el 120 % hacia el borde más
próximo de la franja natural, entrando ligeramente en ella. Se mantiene una
variedad de matices y la protección de L* y gamut. Las correcciones de colores
similares a la piel pueden ser más evidentes por encima de 100. Los campos PP3
son los mismos; las miniaturas del rango nuevo tienen una clave de caché propia.

Es una detección por color: madera, ropa u objetos de colores similares pueden
recibir corrección. Una piel con una dominante muy ajena a la banda de detección
puede no reconocerse. La iluminación cálida o de color forma parte de la escena
y puede requerir bajar la intensidad. No realiza calibración de piel ni
identificación de personas.

Los nuevos campos `SkinEnabled` y `SkinStrength` se guardan en el mismo grupo
compatible de PP3. Los perfiles anteriores mantienen este modo desactivado.
La copia selectiva, Deshacer/Rehacer y el perfil usado por Hotfolder incluyen
ambos campos. B/N conserva su ruta habitual.

## Estimación y límites

Editor y exportación extraen la misma referencia global de hasta 512 píxeles de
lado del mismo origen, con el balance RAW y el perfil actuales. El análisis
emplea hasta unas 16 384 muestras del área de autoniveles, respetando la exclusión
de bordes y las transformaciones. Los recortes ampliados comparten el modelo
inmutable de la foto completa. En exportación se prepara antes de liberar los
datos RAW. Las miniaturas rápidas usan su referencia local hasta recibir el
renderizado fiel del motor.
Las previsualizaciones guardadas con el experimento anterior se invalidan al
cambiar de etapa; las cachés de las fotos que no lo tenían activado se conservan.

La neutralización estima una desviación cromática mediante medianas de las
muestras menos cromáticas. Su amplitud se limita al 12 % del rango tonal común;
se atenúa cerca de blancos y negros y en colores intensos. La corrección válida
se obtiene sin recortar canales a los extremos.

La compresión estima referencias provisionales en los percentiles 1 y 99 de cada
canal, con un rango mínimo protegido. Normaliza únicamente para analizar y
corregir el color, y devuelve los valores a las coordenadas del positivo original
antes de medir o aplicar los niveles reales. Así responde a los colores que se
amplifican al expandir canales con rangos distintos. Usa una transición suave
desde una saturación relativa de 0,2, medida como separación entre canales
dividida por el canal más alto en esas coordenadas. El denominador tiene un
suelo de 0,1 para proteger el ruido cercano al negro. El tramo restante de
saturación recorre toda la respuesta de compresión, por lo que un color oscuro
y saturado también responde de forma visible al deslizador. Los pesos incorporan
los rangos de cada canal para conservar el brillo RGB ponderado; se limita la corrección para evitar
recortes. Las referencias no dependen de los manejadores de niveles ni del look,
por lo que estos no alteran circularmente el propio análisis.

Continúa siendo una estimación experimental, no una calibración de cámara,
película o escáner. Una iluminación cálida intencionada puede requerir bajar la
neutralización. Los ajustes posteriores también pueden modificar la saturación.

## Recursos y validación

Desactivado o sin ninguna intensidad seleccionada, se omite el análisis y se conserva la
ruta anterior de tablas combinadas. Activado, la referencia pequeña y las tablas
tienen tamaño limitado, sin copias completas adicionales del RAW. La corrección
se integra en el recorrido paralelo de inversión/niveles.

`tools/test_raw_color_ui.cc` comprueba:

- Neutralización limitada, brillo RGB ponderado y protección de colores débiles.
- Respuesta de la compresión por separado, muestras inválidas y colores intensos.
- Respuesta progresiva a 0/50/100 en colores oscuros saturados, con protección
  de colores débiles y pequeñas diferencias cromáticas cercanas al negro.
- Arranque mediante los cuatro botones reales (manual/auto, color/B/N), con
  corrección opcional activada y desactivada y pieles desactivadas; conservación
  de perfiles existentes y separación entre selección y tratamiento de la foto.
- Deshacer/Rehacer de la selección, Marcar todo, Mantener, PP3, preferencias y
  copia/persistencia del check en Hotfolder.
- Carga de perfiles con `Adaptive=true` sin atenuación; omisión de esa clave al
  guardar y restauración de la compresión completa, sin el límite retirado.
- Extracción RAW idéntica con el experimento activado o desactivado.
- Coincidencia de la corrección entre imagen completa y ampliación.
- Histograma corregido antes de niveles, brillo y escáner, y respuesta de los
  automatismos a esa medición.
- Recuperación exacta de los píxeles al desactivar o poner las intensidades a cero.
- Pieles rojizas y amarillentas a L* 20/45/75; respuesta progresiva; conservación
  de luminosidad, variedad de tonos, grises y colores ajenos; coincidencia entre
  sRGB y Rec2020; medición temprana del histograma y actualización real del editor
  con el modo de pieles por sí solo.
- Historial, PP3 completos y parciales, copia selectiva, conversión y disponibilidad
  y protección del modo B/N.
- Descarte de histogramas antiguos al cambiar los controles RAW durante un
  procesado, con identificadores de entrada compartidos con la autoconversión.
- Activación y cambios de intensidad en un RAW ya positivado mediante el
  coordinador real y comparación de los píxeles de la previsualización. El
  evento debe invalidar todas las etapas posteriores a la extracción RAW
  (`ALLNORAW`); invalidar únicamente `M_INIT` dejaba en pantalla el resultado
  anterior aunque los nuevos parámetros sí se guardasen y se usasen al exportar.

Se han ejecutado regresiones de automatismos, detalle, Hotfolder, historial,
balance RAW y editor, y pruebas de la cadena de negativos. La comparación aislada
con `IMG_0142.CR2` mantiene todos los ajustes y cambia únicamente la compresión
entre 0, 50 y 100, dejando la neutralización en cero. Las exportaciones están en
`build/raw-color-comparison/compression-0.png`, `compression-50.png` y
`compression-100.png`. En este RAW concreto, el cambio de compresión 0 a 100
afecta al 34,05 % de los píxeles exportados; la diferencia absoluta media por
canal pasa de 0,264 a 1,976 en escala de 8 bits frente a la respuesta anterior.
Estos valores describen esta comparación, no una intensidad garantizada para
todas las fotos. `compression-previous.png` conserva el resultado anterior a 100.

La comparación aislada de pieles está en `build/skin-color-comparison/skin-0.png`,
`skin-50.png` y `skin-100.png`, con neutralización y compresión a cero. En este RAW,
la corrección 100 modifica el 15,00 % de los píxeles, con una diferencia absoluta
media por canal de 0,420 en 8 bits y un máximo de 27. Estos datos verifican la
respuesta del control, no certifican la naturalidad del resultado.

La ampliación está comparada en `build/skin-expanded-comparison/`: las
exportaciones del RAW a 0, 50 y 100 son idénticas antes y después. A 150 se observa
corrección adicional: 18,34 % de píxeles distintos respecto a intensidad cero,
diferencia absoluta media de 0,984 por canal en 8 bits, máximo 33. A 100 esos
valores son 15,00 %, 0,420 y 27. Son medidas de este RAW concreto.

La comprobación de retirada está en `build/positive-color-restored/`. El RAW
`IMG_0142.CR2` produce píxeles idénticos con `Adaptive=true` y `Adaptive=false`
en el PP3 antiguo. Frente a la corrección desactivada, a intensidad 50 la
diferencia absoluta media por canal es 1,524 en 8 bits, con máximo 46.

Validación ejecutada en macOS arm64; no se han probado binarios Windows o Linux.

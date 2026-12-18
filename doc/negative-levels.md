# Inversión y niveles RGB independientes

## Distribución del panel

El panel agrupa los controles en cuatro secciones con iconos: **Área de análisis**,
**Positivado**, **Ajustes automáticos** y **Color y acabado**. En Positivado,
**Color** y **B/N** ejecutan la autoconversión; **Inversión manual** despliega
las alternativas que conservan los ajustes actuales. **Restablecer foto**
permanece visible debajo.

Los filtros de los ajustes automáticos se agrupan en **Detalle y limpieza**.
La ayuda y el número de opciones seleccionadas se consultan al pasar el cursor,
sin párrafos explicativos en el panel. En Color y acabado, **Balance de blancos RAW** y
**Salida y controles por canal** empiezan plegados. Los niveles gráficos,
autoniveles, pipetas y aspecto de escáner permanecen accesibles. Plegar estos
apartados no modifica sus ajustes.
Los apartados plegables tienen una presentación plana, sin marco ni fondo
independiente, con la misma jerarquía visual que los demás controles.

El estado del área se consulta en la ayuda del botón, para dejar más espacio a los controles.

Usar la pipeta de balance de blancos RAW establece una nueva referencia para los
botones de ajuste fino y pone sus desplazamientos a cero. Los autoniveles
conservan esa referencia: el primer paso de color no recupera el balance anterior
a la pipeta. Un cambio al balance automático espera a que se resuelva su valor
antes de habilitar de nuevo estos botones.
También se corrige la referencia al primer paso si se abre un perfil antiguo
con un balance de pipeta distinto de su referencia guardada.

## Curvas de puntos

El panel independiente **Curvas de puntos**, en Exposición, debajo de Exposición,
ofrece una curva general **RGB** y las curvas **R**, **G** y **B**. Funciona con
RAW normales y con ambas herramientas de negativos. Se procesa después de
Curva 2 y antes de las curvas RGB nativas; el aspecto de escáner del positivado
ya está aplicado. No necesita activar la inversión.

Un clic añade un punto; arrastrar lo modifica. **Entrada** y **Salida** editan el
punto seleccionado en una escala de 0 a 255. Doble clic devuelve un punto interior
a la diagonal conservando su entrada; en los extremos recupera las esquinas
(0, 0) y (255, 255). El clic derecho o Suprimir elimina un punto interior.
Las flechas desplazan el punto; Mayús amplía el paso. **Restablecer canal**
actúa sobre la curva visible y **Restablecer todo** sobre las cuatro.

Cada edición terminada añade su propio paso al historial. Un arrastre completo
se deshace con una sola pulsación de Cmd/Ctrl+Z, conservando los ajustes previos
y los demás canales. La previsualización durante el arrastre no añade pasos
intermedios. Escape cancela el gesto; seleccionar un punto sin moverlo no
genera historial. Rehacer y editar después de Deshacer siguen el historial
habitual del programa.

Las curvas usan interpolación spline y coordenadas con gamma sRGB, como las
curvas RGB nativas. La general se aplica primero y después cada canal. El manejo
sigue el modelo de curvas por puntos de Lightroom; no reproduce su motor de
color ni su interpolación propietaria. Las curvas se guardan en el grupo
`Point Curves` del PP3 y se pueden copiar mediante el pegado parcial.
Las curvas neutras o desactivadas no modifican la imagen ni generan tablas
adicionales para el procesamiento.

`tools/test_point_curves_ui.cc` comprueba eventos reales de edición y reinicio,
canales independientes, límites, tablas, persistencia y perfiles parciales.
`tools/test_point_curves_pipeline.py` comprueba exportaciones reales, identidad,
independencia de canales, negativos de ambas herramientas y RAW sin invertir.
`tools/test_negative_raw_wb_rebase_ui.cc` comprueba la secuencia pipeta,
autoniveles y ajuste fino con el coordinador real del programa.

Los manejadores del histograma muestran su nombre y valor al pasar el cursor;
durante el arrastre, el valor aparece sobre la gráfica. El doble clic conserva
su función de reinicio. Los números de entrada y salida siguen sincronizados
con los deslizadores aunque su apartado esté plegado.

El apartado **Color y acabado → Aspecto de escáner** permite probar
**Frontier**, desactivado por defecto y con intensidad
inicial de 25 %. Su procedencia, límites y validación se describen en
[frontier-approximation.md](frontier-approximation.md).

## Ajustes automáticos

La sección **Ajustes automáticos**, situada entre **Positivado** y **Color y acabado**, incluye
**Brillo automático**, **Balance RGB automático**, **Aspecto de escáner**,
**Microcontraste**, **Reducción de ruido impulsivo**, **Reducción de ruido** y
**Mantener**. Las opciones automáticas están desactivadas por defecto.
La casilla **Marcar todo** activa o desactiva las seis opciones con un solo clic.
Muestra un estado parcial cuando solo algunas están marcadas; pulsarla en ese
estado marca las seis. **Mantener** se controla por separado. Marcar todo respeta
esa preferencia y no añade un ajuste independiente al perfil.
Marcarlas no aplica una corrección:
se ejecutan al pulsar **Auto niveles** o **Autoconvertir**. El orden es niveles,
balance RGB y finalmente brillo, utilizando la misma selección manual o
exclusión porcentual del borde.

**Aspecto de escáner** activa el aspecto seleccionado en la herramienta manual
de Color, con su intensidad predeterminada, durante el primer positivado en
color. Actualmente el selector ofrece **Frontier**, con intensidad inicial
de 25 %. La herramienta manual conserva su casilla **Activar** y permite cambiar
la selección y su intensidad después. La selección se guarda como
`Negative Levels/ScannerLook`; los perfiles antiguos seleccionan Frontier.
El catálogo compartido `rtengine/negativescannerlook.h` define las opciones y sus
intensidades predeterminadas para la interfaz y la aplicación automática.
Repetir Auto o abrir una foto ya positivada respeta el aspecto existente.

**Balance RGB automático** usa exactamente la rutina del botón homónimo inferior:
iguala las medias de los canales del positivo ajustando las gammas. Conserva los
extremos de entrada y salida. Es un método de promedio neutro y puede requerir
una selección representativa o una pipeta en escenas dominadas por un color.
En blanco y negro se omite el balance, aunque se conserva la casilla para una
futura conversión en color. Los valores del último Auto incluyen las gammas
obtenidas, de modo que los reinicios recuperan ese resultado. Si falla la
estimación, se conservan las gammas y se informa sin impedir los demás ajustes.
La casilla se guarda en `Negative Levels/AutoRGBBalance`.

**Microcontraste**, **Reducción de ruido impulsivo** y **Reducción de ruido**
activan las herramientas originales al autoconvertir o aplicar Auto niveles,
tanto en color como en blanco y negro. Conservan los valores de sus controles;
en una foto nueva utilizan sus valores predeterminados. Los controles manuales
permanecen en sus paneles habituales. Desmarcar una de estas casillas no
desactiva una herramienta ya aplicada. El área de autoniveles limita la
medición de niveles, balance y brillo; estos tres filtros actúan sobre la imagen.
Sus casillas se guardan en `Negative Levels/AutoMicrocontrast`,
`Negative Levels/AutoImpulseDenoise` y `Negative Levels/AutoDenoise`.

**Mantener** recuerda las seis casillas para las próximas fotos sin convertir.
Es una preferencia global que persiste entre sesiones, no un ajuste de píxeles
ni un paso del historial. Solo se aplica al abrir una foto; no se impone al
recorrer el historial o cargar un perfil. Se protegen las fotos con inversión
activada, un último Auto guardado, una referencia RAW del positivado o la
herramienta nativa Negativo de película activada. Abrir una foto ya convertida
no modifica sus ajustes ni las preferencias recordadas. Cambiar explícitamente
una de las casillas mientras Mantener está marcado actualiza la opción recordada;
desmarcar Mantener deja de imponerlas a las siguientes fotos sin revertir las
casillas de la foto actual. Restablecer foto continúa aplicando valores neutros.

Las preferencias se guardan como `GUI/NegativeLevelsKeepAutoSettings`,
`NegativeLevelsRememberedBrightness`, `NegativeLevelsRememberedRGBBalance`,
`NegativeLevelsRememberedFrontier`, `NegativeLevelsRememberedMicrocontrast`,
`NegativeLevelsRememberedImpulseDenoise` y `NegativeLevelsRememberedDenoise`.
Las casillas por foto se conservan al autoconvertir. Todo el conjunto de niveles,
balance, brillo y activación de filtros se notifica mediante el evento Auto
existente.

### Brillo automático

El resultado se aplica al **mismo deslizador Brillo de Exposición**
(`Exposure/Brightness`), que permanece editable. No se añade otro multiplicador,
gamma ni etapa de renderizado. La estimación utiliza los nuevos puntos negro y
blanco, las gammas actuales y los límites de salida. En monocromo usa únicamente
el juego de niveles visible. Los histogramas se miden antes del revelado del
positivo, por lo que exposición, contraste, curvas y otros ajustes posteriores
no intervienen en la medición y pueden cambiar el aspecto final.

La medición adapta el objetivo al carácter tonal de la selección. Combina
percentiles por canal con pesos RGB, la mediana y la proporción gradual de
sombras y luces. Una escena ordinaria recibe una corrección moderada hacia
los tonos medios; un fondo predominantemente oscuro conserva ese carácter,
con un pequeño sesgo a oscurecer, y una escena predominantemente clara conserva
su luminosidad. Los pequeños focos luminosos ya no obligan a aclarar el fondo.

El objetivo ordinario es el promedio entre la mediana ponderada y 0,5. La
confianza en una escena oscura lo aproxima al 90 % de su media actual; la de
una escena clara lo aproxima a su propia media. Estas transiciones son suaves.
Para correcciones positivas, el primer cuartil limita la ganancia de sombras
a un factor entre 1 y 1,6 en coordenadas con gamma. El percentil 95 limita el
aclarado adicional de las luces útiles a 0,03. Se sigue resolviendo la curva
NURBS original de Brillo y se elige el entero más próximo dentro del rango
nativo −100 a 100, sujeto a esas protecciones.

Es una heurística tonal conservadora, no reconocimiento de objetos ni una
medición física de subexposición o ruido. Los histogramas RGB no contienen
posición ni textura; no permiten distinguir con certeza un negativo poco
expuesto de una escena oscura intencionada. Los umbrales iniciales se han
comprobado con escenas sintéticas y una captura real nocturna, y pueden
necesitar ajuste para otras películas, cámaras o tipos de iluminación.
Repetir Auto con la misma entrada y niveles no acumula brillo, ya que se calcula
un valor absoluto. Si no hay datos válidos o tonos que respondan a la curva, se
conserva el brillo anterior y se muestra un aviso; los niveles sí se aplican.

El cambio de brillo se notifica junto con los autoniveles, participa en el
historial y se guarda en su clave habitual. La casilla se guarda como
`Negative Levels/AutoBrightness` y se conserva al autoconvertir. Los perfiles
anteriores mantienen la opción desactivada. Desmarcarla no revierte el brillo
ya aplicado. La inversión manual y el balance RGB automático no disparan este
cálculo. Para impedir que se sobrescriba el resultado, se desactivan la
autoexposición general y la coincidencia de histograma al aplicar el brillo;
se conservan los demás valores del panel Exposición.

`tools/test_negative_autobrightness_ui.cc` comprueba la activación opcional,
sincronización con el control real, notificación conjunta, áreas claras/oscuras,
repetibilidad, monocromo con niveles ocultos distintos, Auto pendiente,
persistencia PP3, datos vacíos/recortados y callbacks de autoexposición obsoletos.
Incluye escenas oscuras, focos pequeños, escenas ordinarias y claras, colores
saturados, protección de sombras/luces y estabilidad al variar el número de
muestras y la resolución del histograma.
La prueba CLI comprueba que la casilla sola no introduce una corrección de
píxeles independiente. En una comparación con un RAW nocturno y los mismos
ajustes de niveles, color y Frontier, el criterio anterior proponía Brillo +52
y el nuevo propone −6. Solo difiere el valor de Brillo entre ambos perfiles
de prueba; el RAW y el perfil original se conservaron.

`tools/test_negative_auto_settings_ui.cc` compara el botón manual con el balance
integrado en Auto, verifica que el brillo utiliza las gammas resultantes, las
instantáneas de reinicio, Auto pendiente y monocromo. Comprueba también PP3,
preferencias persistentes, adopción en fotos nuevas, protección de fotos
convertidas y lecturas del historial que no alteran las opciones recordadas.
La prueba CLI confirma que ninguna casilla introduce una corrección separada
al exportar.

`tools/test_negative_auto_detail_ui.cc` comprueba las ocho combinaciones de las
tres casillas nuevas con las herramientas nativas, la conservación de sus
valores, una sola notificación por Auto, autoconversión pendiente, blanco y
negro, persistencia PP3 y preferencias de Mantener. La prueba CLI comprueba que
guardar las casillas no aplica filtros adicionales al exportar: el resultado se
controla mediante los parámetros nativos de cada herramienta.

## Área de análisis editable y guía de bordes

**Seleccionar área de autoniveles** permite dibujar un rectángulo y después
redimensionarlo con ocho manejadores: cuatro esquinas y cuatro puntos medios
de los lados. Dentro del rectángulo el cursor pasa a ser una mano; al arrastrar
se mueve el área completa, conservando sus dimensiones y los límites de la
imagen. Durante el movimiento la mano aparece cerrada. Los manejadores conservan
su tamaño en pantalla al cambiar el zoom. Puedes dibujar de nuevo fuera del
rectángulo. Si no existe una selección manual, activar la herramienta no dibuja
el borde porcentual: la imagen permanece sin rectángulo hasta empezar a dibujar.
Una selección manual existente sí reaparece para poder editarla.
Mientras se edita o previsualiza el área, el exterior de la selección aparece
oscurecido. El interior conserva su luminosidad y el contorno y los manejadores
se dibujan por encima. Esta guía funciona tanto en la selección manual como en
la previsualización del borde porcentual; sigue el movimiento, el tamaño y el
zoom. Es solo una superposición de pantalla: no modifica la imagen, el muestreo
ni los parámetros guardados, y no se muestra al usar las pipetas.

**Alt/Opción** durante el arrastre
redimensiona de forma simétrica respecto al centro del rectángulo inicial;
también permite dibujar una selección nueva desde el centro. Los límites se
ajustan a la imagen y se impide invertir o anular un rectángulo al redimensionar.

Los cambios se confirman al soltar el ratón, con un paso de historial por
arrastre, y se guardan en las coordenadas relativas `Area0`–`Area3` existentes.
El clic derecho cancela un arrastre sin guardar su resultado y sale de la
edición. Al abrir otra herramienta de edición o cambiar de foto se retiran
las guías. Las pipetas y la edición del área siguen siendo modos excluyentes.

El **icono de ojo**, junto al porcentaje de borde excluido, sustituye la casilla
Previsualizar área. Muestra la zona utilizada en Auto, balance RGB y brillo,
y permite moverla con la mano o redimensionarla con los mismos ocho manejadores
y Alt/Opción. Sin selección previa refleja el porcentaje y su redondeo a píxeles;
si había una selección manual, muestra esa área. La selección manual y el ojo
son modos de edición excluyentes. Activar o desactivar el ojo no modifica el
muestreo ni añade historial. La visibilidad se desactiva al cambiar de foto o
entrar en otra herramienta de edición.

Editar el borde desde el ojo guarda su rectángulo en `Area0`–`Area3` y marca
`AreaFollowsBorder=true`. La edición directa afecta solo a esa foto, sin cambiar
el porcentaje recordado ni desactivar **Mantener borde**. El deslizador sigue
disponible y cambia el tamaño del área alrededor de su centro, conservando las
proporciones hasta alcanzar los límites de la imagen. La escala es proporcional
a `(100 − 2 × porcentaje)` con respecto al último ajuste directo. Volver al
porcentaje de partida recupera la forma anterior, incluso después de alcanzar
un límite con el deslizador. Arrastrar y redimensionar se confirman al soltar,
con un paso de historial. El clic sin movimiento no crea una edición local.

**Mantener borde** continúa recordando el porcentaje elegido con el deslizador
para otras fotos; al volver a abrir una foto con borde editado se conserva su
rectángulo y su porcentaje guardado. **Eliminar selección** elimina también el
ajuste local, restaura el borde porcentual y mantiene el ojo si estaba activo.
Los perfiles antiguos conservan su comportamiento habitual, con
`AreaFollowsBorder=false`.

Tanto el margen porcentual como la selección manual se miden en coordenadas
de la imagen mostrada: con transformaciones geométricas, el histograma se toma
de una copia transformada del negativo. La inversión real sigue en su etapa
temprana habitual. Esto también alinea el margen porcentual con la guía visible;
puede cambiar los siguientes cálculos Auto en fotos con geometría corregida,
pero no modifica por sí solo los niveles guardados ni los píxeles exportados.

Validación: `tools/test_negative_area.cc` cubre los ocho tipos de redimensionado,
simetría, límites, traslación y escala porcentual; `tools/test_negative_area_ui.cc`
comprueba activación manual sin rectángulo, el icono, movimiento con mano,
manejadores de tamaño fijo, Alt, dibujo inverso, confirmación única,
cancelación, PP3, escala reversible, preferencias de borde, reapertura,
cambio de foto y exclusión con pipetas.
También pasan las regresiones existentes de exportación de niveles.

## Editor visual integrado de niveles

En **Color**, el **Balance de blancos RAW** aparece antes de **Niveles**.
El editor visual y su selector de canal están en **Color → Niveles**, encima de
**Auto niveles** y **Restablecer niveles**. Los deslizadores numéricos de salida
permanecen en su sección anterior y siguen sincronizados con el editor.

El doble clic sobre un manejador de entrada recupera su valor del último
Auto (incluidos los medios guardados al pulsarlo). Sin Auto previo se recuperan
negro 0, gamma 1 y blanco 1. Negro y blanco de salida recuperan 0 y 1;
el manejador superior de medios recupera la misma gamma que el inferior.
En RGB cada canal vuelve a su propio valor; al seleccionar un canal solo se
restablece ese canal. Si recuperar un extremo exige mover el otro para evitar
que se crucen, se mueve también ese extremo. Se conservan el área, el borde,
los valores Auto guardados y los demás grupos. El reinicio se puede deshacer.

El doble clic en la pista de cualquier deslizador estándar equivale a su
botón de restablecer: recupera el valor predeterminado vigente para ese control
(en los niveles, el último Auto), o cero en modo relativo. Funciona también
con escalas logarítmicas y herramientas que actualizan solo al soltar. Se
cancelan las actualizaciones pendientes para conservar el valor restablecido.
En un control de umbral se restablece todo su grupo de manejadores; el
deslizador de brillo del histograma vuelve a su brillo nominal de 1.

El selector RGB/Rojo/Verde/Azul y el histograma permiten ajustar los niveles
con seis manejadores. Los inferiores controlan negro, medios y blanco de
entrada; los superiores, negro, medios vinculados y blanco de salida.
En blanco y negro, el histograma se dibuja en gris; en color conserva los colores
de cada canal. Tres líneas unen los manejadores de entrada con sus respectivos
manejadores de salida, siguiendo sus posiciones. Son guías visuales y no
modifican los ajustes ni la interacción. El histograma representa
el positivo antes de los niveles, con escala vertical logarítmica para hacer
visibles las colas. Su área de medición sigue siendo la selección o el borde
configurado para Auto. Al cargar otra foto se elimina el histograma anterior
hasta recibir el correspondiente a la nueva imagen.

RGB desplaza juntos los canales, conservando sus diferencias y respetando el
límite del primero que lo alcance. En ese modo la posición de los manejadores
corresponde al rojo; seleccionar un canal muestra y modifica solo sus valores.
En monocromo se utiliza un único canal. Los controles numéricos y los
deslizadores existentes permanecen sincronizados y permiten editar con teclado.
Cambiar el canal mostrado no altera la imagen ni el historial.
Al iniciar el programa, el selector de los deslizadores de balance RGB muestra
**Tonos medios** por defecto. Cambiar este grupo visible no altera los valores.

Los medios superiores e inferiores controlan la misma gamma. El inferior señala
el tono de entrada que sale a la mitad del rango de salida; el superior señala
la salida del punto medio del rango de entrada. Su posición es
`negroSalida + (blancoSalida − negroSalida) × 0.5^(1/gamma)`.
Mover el superior a la derecha aclara los tonos medios y a la izquierda los
oscurece. Ambos se actualizan juntos, respetan el rango de gamma 0,1–10,
funcionan en RGB, por canal y en monocromo, y comparten el reinicio mediante
doble clic. No se añade otra transformación tonal ni nuevas claves al perfil.

La transformación de salida es `negroSalida + (blancoSalida - negroSalida) *
positivoConNiveles`. Los valores de salida se guardan por canal como
`OutputBlack0`–`2` y `OutputWhite0`–`2` dentro de `Negative Levels`. Sus valores
por defecto 0 y 1 conservan el resultado de los perfiles anteriores. Se aplican
en vista previa, detalle, miniaturas y exportación mediante la LUT existente.
Restablecer niveles devuelve también estos límites a 0 y 1. Auto conserva los
límites de salida; las pipetas y el balance RGB automático los tienen en cuenta.

Los deslizadores que utilizan el control compartido `Adjuster` agrupan sus
notificaciones durante un arrastre con ventanas de 16–40 ms. Los números y el
manejador responden inmediatamente; al soltar se confirma el valor final y se
cancelan entregas pendientes. Se conserva el funcionamiento de las herramientas
que solicitan procesar solo al soltar. Los tiempos de escritura numérica y los
controles especializados de curvas o umbrales conservan sus mecanismos propios.
Esto reduce la sobrecarga de eventos; el tiempo de renderizado sigue dependiendo
del tamaño de la foto y de las herramientas activadas.

Validación: `tools/test_levels_editor_ui.cc` comprueba manejadores RGB y por
canal, salida, medios superiores vinculados, rangos de salida modificados,
límites de gamma, monocromo, PP3, restauración mediante lectura, pipeta,
agrupación de 1.000 cambios, valor final sin entregas obsoletas y herramientas
con actualización solo al soltar. La prueba CLI existente verifica límites de
salida y reapertura, además de las regresiones previas de inversión y niveles.

## Orden de procesamiento

```
RAW → demosaico / balance de blancos / espacio de trabajo
    → inversión → niveles RGB (negro, tonos medios, blanco)
    → revelado del positivo (exposición, curvas de tono y curvas RGB, etc.)
```

La herramienta **Negativo: inversión y niveles RGB** está en la pestaña
**Exposición**, antes del panel de exposición. Sus parámetros no utilizan ni
modifican las curvas de exposición o las curvas RGB. Es una secuencia fija de
etapas, no un sistema de capas arbitrarias con máscaras, opacidad o reordenación.

`ImProcFunctions::negativeLevelsProcess` se aplica después de convertir al
espacio de trabajo y antes de `firstAnalysis` y del procesado tonal posterior.
Se llama desde los cuatro recorridos: `improccoordinator.cc` (vista previa),
`dcrop.cc` (detalle), `simpleprocess.cc` (exportación) y `rtthumbnail.cc`
(miniaturas). Los cambios del panel
usan `ALLNORAW` para reconstruir esa etapa temprana y las etapas posteriores.

El demosaico, el balance de blancos, ajustes propios de entrada RAW y algunas
operaciones técnicas siguen siendo anteriores. No se mueve todo el pipeline.
El Auto de exposición general sigue utilizando su análisis RAW existente;
el botón Auto de este panel es el que está diseñado para los niveles del positivo.

## Inversión y tonos medios

Se reutiliza `CurveFactory::RGBCurve` con la curva `(0,1),(1,0)`. La fábrica
existente usa coordenadas con gamma sRGB y genera una LUT que opera sobre datos
lineales. No se aplica `1-x` directamente a las muestras originales del sensor.

Para cada canal se compone la inversión con sus propios niveles en una LUT:

```
z = clamp((positivo - negro) / (blanco - negro), 0, 1)
salida = z ** (1 / gamma)
```

Hay nueve controles: negro, tonos medios y blanco de rojo, verde y azul.
Gamma 1 es neutro; valores mayores aclaran los medios tonos y menores los
oscurecen. Negro y blanco mantienen sus extremos. Auto modifica solo negro y
blanco, conservando los tonos medios. El motor limita los parámetros inválidos
para evitar divisiones por cero y potencias no válidas.

**Invertir / restablecer niveles** activa la herramienta y restablece negro=0,
blanco=1 y gamma=1 en los tres canales. Conserva el porcentaje de borde y el área. Desactiva la antigua inversión
de película y el modo blanco y negro para evitar una doble inversión. Desactivar el panel omite inversión y niveles.

Los valores finitos fuera del rango 0–65535 se limitan antes de invertir;
esto evita mantener valores negativos/sobreexpuestos sin invertir. Los valores
no finitos se omiten en el histograma. Esta operación no pretende conservar HDR.

## Auto y exclusión de bordes

Se calculan tres histogramas `LUTu` independientes de 4096 bins en la entrada
de esta etapa, antes de inversión y niveles, en coordenadas con gamma sRGB.
Cada hilo acumula sus conteos y los combina mediante una sección crítica.
Los mismos valores son válidos al cambiar las curvas posteriores: esas curvas
no participan en el análisis. Repetir Auto no acumula correcciones.

El cálculo descarta `floor(N/1000)` muestras en cada extremo por canal, toma los
bordes externos de los bins retenidos e invierte esas coordenadas para obtener
negro y blanco del positivo. Los canales constantes conservan 0–1; si no hay
muestras, Auto queda desactivado. La suma de conteos usa 64 bits.

**Excluir borde por lado (%)** admite 0–49 % en pasos de 0,1 %. Un 5 % excluye
el 5 % del ancho en izquierda y derecha, y el 5 % del alto arriba y abajo.
Se redondea hacia abajo a píxeles completos, dejando al menos un píxel por
 dimensión. Solo cambia el muestreo; los niveles se aplican a toda la imagen.
El margen automático se define sobre la vista previa anterior al recorte.
No hay detección automática del borde.

Al cambiar el margen se invalida el histograma y se solicita un nuevo procesado.
Las notificaciones pendientes de un margen, área, modo o solicitud de
autoconversión distintos se descartan en la interfaz.
Espera a que termine el procesamiento antes de pulsar Auto.

## Perfiles y compatibilidad

`NegativeLevelsParams` guarda Enabled, Border y Black/White/Gamma por canal en
el nuevo grupo PP3 **Negative Levels**. Se incluye en valores predeterminados,
comparación de parámetros y aplicación de perfiles parciales. El grupo se copia
como una unidad. Las curvas de revelado siguen en sus grupos originales.

Los PP3 de la primera prueba conservan sus curvas inversas anteriores; no se
convierten automáticamente porque cambiar la posición de esa operación cambia
el resultado. Para el nuevo flujo, usa un perfil neutro o restablece aquellas
curvas inversas antes de activar este panel. Desactiva también la herramienta
Negativo de película existente si estaba activa para evitar una doble inversión.
La antigua clave RGB Curves/AutoLevelsBorder se conserva por compatibilidad;
la herramienta nueva utiliza Negative Levels/Border.

## Compilación y pruebas

La versión independiente compila e instala correctamente en macOS 15.5 arm64,
con AppleClang 17, CMake 4.4.3 y OpenMP. La aplicación se ha lanzado con una
rampa PNG de prueba y una configuración separada. Persiste un aviso GTK de
`gtk_window_add_accel_group` en el arranque que no detiene el proceso.
No se ha validado visualmente un negativo RAW real con esta nueva versión.

Pruebas ejecutadas:

- `tools/test_negativelevels.cc`: histogramas vacíos/constantes, colas,
  canales distintos, exclusión de un marco brillante, dimensiones pequeñas,
  tonos medios, monotonía, extremos y parámetros inválidos.
- `tools/test_negativelevels_pipeline.py`: exportación real por CLI; inversión,
  exposición positiva que aclara el positivo, curva posterior que lo oscurece,
  tonos medios, margen que no cambia la imagen renderizada y guardado/reapertura
  PP3 con resultado idéntico y sin sobrescribir las curvas RGB.

Desde la raíz del proyecto:

```sh
clang++ -std=c++11 -Wall -Wextra -pedantic -I. tools/test_negativelevels.cc -o /tmp/test_negativelevels
/tmp/test_negativelevels
python3 tools/test_negativelevels_pipeline.py build/Release/MacOS/rawtherapee-cli
```

Dependencias instaladas en este equipo:

```sh
/opt/homebrew/bin/brew install cmake ninja pkgconf gtkmm3 gtk-mac-integration exiv2 libiptcdata librsvg little-cms2 lensfun fftw libomp fmt libraw
```

Compilación reproducible:

```sh
PATH=/opt/homebrew/bin:$PATH /opt/homebrew/bin/cmake -S . -B build-negative-levels -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DOSX_DEV_BUILD=ON \
  -DCACHE_NAME_SUFFIX=_negative_levels -DCMAKE_PREFIX_PATH=/opt/homebrew \
  -DWITH_SYSTEM_FMT=ON -DWITH_SYSTEM_LIBRAW=ON \
  -DOpenMP_ROOT=/opt/homebrew/opt/libomp -DCMAKE_OSX_DEPLOYMENT_TARGET=15.5 \
  -DCMAKE_EXE_LINKER_FLAGS=-L/opt/homebrew/lib
/opt/homebrew/bin/cmake --build build-negative-levels --parallel 4
/opt/homebrew/bin/cmake --install build-negative-levels
./build/Release/MacOS/rawtherapee
```

JPEG XL no está habilitado en esta compilación. Se utilizan fmt y LibRaw de
Homebrew. El ejecutable instalado está en `build/Release/MacOS/rawtherapee`.
Los registros de esta versión son `build-negative-levels/build-independent.log`
y `build-negative-levels/run-independent.log`.

## Prueba manual

1. Abre un negativo RAW con perfil neutro y Negativo de película desactivado.
2. En Exposición, abre **Negativo: inversión y niveles RGB** y pulsa Invertir.
3. Ajusta el porcentaje de borde, espera y pulsa Auto.
4. Ajusta negro, tonos medios y blanco de cada canal.
5. Edita exposición y curvas de tono/RGB. Los nueve valores de niveles deben
   permanecer intactos y las curvas deben operar sobre el positivo.
6. Repite Auto: con la misma entrada y margen deben repetirse negro y blanco,
   sin restablecer los medios tonos.
7. Guarda y reabre el PP3, compara vista previa, detalle al 100 % y exportación.
8. Comprueba deshacer/rehacer, cambio de imagen y desactivación del panel.

Las operaciones RGB y las curvas de tono aún pueden cambiar el color por su
propio diseño. Separar las etapas resuelve el orden de la inversión, no añade
corrección de máscara naranja, calibración de película ni neutralización avanzada.
La nueva interfaz permanece desactivada en modo por lotes.

## Archivos relevantes

- Panel independiente: `rtgui/tools/negativelevels.{cc,h}`.
- Panel RGB restaurado: `rtgui/tools/rgbcurves.{cc,h}`.
- Registro y ubicación: `rtgui/toolpanelcoord.{cc,h}`, `rtgui/toollocationpref.cc`,
  `rtgui/CMakeLists.txt`.
- Motor: `rtengine/improcfun.{cc,h}`, `rtengine/negativelevels.h`,
  `rtengine/improccoordinator.cc`, `rtengine/dcrop.cc`, `rtengine/simpleprocess.cc`.
- Parámetros: `rtengine/procparams.{cc,h}`, `rtgui/paramsedited.{cc,h}`.
- Histogramas: `rtengine/rtengine.h`, `rtgui/editorpanel.{cc,h}`.
- Textos: `rtdata/languages/default`, `rtdata/languages/Espanol (Castellano)`.
- Pruebas: `tools/test_negativelevels.cc`, `tools/test_negativelevels_pipeline.py`.


## Ampliación: restaurar Auto, selección y autoconversión

- Los botones de restaurar negro, blanco y tonos medios recuperan el último
  estado obtenido al pulsar Auto. Auto sigue conservando los tonos medios;
  se guarda su valor en ese momento. Antes del primer Auto se usan 0/1/1.
  Si recuperar un extremo exige mover el otro para mantener un intervalo
  válido, también se ajusta ese otro extremo. Los valores se guardan en el PP3
  y participan en el historial.
- **Cmd+Z** deshace desde el historial general del editor en macOS;
  **Cmd+Mayús+Z** rehace. Funcionan con las demás herramientas de edición.
  Se mantienen Ctrl+Z y Ctrl+Mayús+Z. Los arrastres continuos conservan la
  agrupación habitual del historial. No deshacen operaciones del sistema
  de archivos, como borrar una foto.
- **Seleccionar área de autoniveles** permite arrastrar un rectángulo en la
  vista previa, en cualquier dirección. La selección pertenece a esa foto,
  se guarda en su PP3 y se puede deshacer. Mientras existe una selección,
  esta sustituye a la exclusión porcentual del borde. **Usar toda la imagen**
  elimina la selección y vuelve al margen configurado. El rectángulo permanece
  visible mientras la herramienta de selección está activa. Desactiva el
  botón para volver a navegar normalmente.
- El muestreo manual utiliza las coordenadas de la vista previa mostrada.
  Si hay transformaciones geométricas se genera una copia transformada para
  el histograma; la inversión real permanece antes del revelado del positivo.
  El área es un rectángulo relativo al encuadre: si después cambias la geometría
  o la restableces con un perfil, revisa la selección.
- **Invertir negativo en blanco y negro** activa también Blanco y negro en
  Color. Después de invertir se calcula la luminancia del positivo en el espacio de
  trabajo y se
  presenta un único grupo de negro, medios y blanco. No depende de los niveles
  ocultos de verde y azul.
- **Autoconvertir negativo en color / blanco y negro** aplica los valores del
  perfil Neutro, activa la inversión correspondiente, solicita el balance de
  blancos automático RGB gris y espera su histograma para aplicar Auto.
  Conserva el área de esa foto y el margen. La variante monocroma activa
  Blanco y negro en Color. El proceso completo forma un paso del historial;
  una edición intervenida por el usuario cancela la aplicación automática
  pendiente de niveles.

Las claves nuevas de `Negative Levels` son `Monochrome`, `Area0`–`Area3`,
`HasAuto` y `LastAutoBlack/White/Gamma0`–`2`. Los PP3 anteriores mantienen sus
valores predeterminados y siguen siendo compatibles. El identificador interno
para descartar histogramas obsoletos no se guarda en el PP3.

Validación de esta ampliación: compilación de interfaz y CLI, pruebas unitarias
de límites/áreas y exportaciones CLI con rampas grises y de color, modo monocromo,
selección que no altera por sí sola los píxeles, y persistencia de área y último
Auto. Falta la comprobación interactiva con negativos RAW reales, incluyendo
los atajos de teclado, el arrastre y la autoconversión completa.

### Comprobación interactiva pendiente

1. Abre dos fotos distintas y selecciona un área diferente en cada una.
2. Pulsa Auto, modifica un control y restáuralo: recupera el valor guardado.
3. Cambia exposición, balance de blancos y niveles de distintos canales;
   recorre los pasos con Cmd+Z y Cmd+Mayús+Z.
4. Invierte en blanco y negro: comprueba el panel Color y el único canal.
5. Autoconvierte cada variante; espera a que termine y deshaz todo con Cmd+Z.
6. Guarda/reabre las fotos y verifica que sus áreas y valores Auto son distintos.
7. Repite la selección con zoom, recorte y corrección geométrica.


## Actualización de miniaturas

Las miniaturas procesadas aplican la inversión y los niveles en espacio de
trabajo, antes del análisis tonal, igual que el editor. Los cambios de
`negativeLevels` solicitan regenerar la miniatura a través del mecanismo
existente de actualización al finalizar el procesado de la vista previa.
Las miniaturas RAW rápidas pasan al recorrido procesado cuando la foto tiene
ajustes, utilizando el mecanismo existente de mejora de miniaturas.

Validado con el generador real `Thumbnail::processImage`, sin interfaz gráfica:
inversión de una rampa, cambio del canal rojo, salida monocroma y recuperación
de la miniatura original al desactivar la inversión. La comprobación visual
del refresco en el explorador queda pendiente.


## Restablecer una foto

**Restablecer foto** aplica los parámetros del perfil Neutro al revelado,
conservando los giros, volteos y el ángulo de enderezado. También elimina el área de autoniveles, los valores del último
Auto y desactiva la inversión y Blanco y negro. Cancela cualquier aplicación
pendiente de autoniveles. La operación se registra en el historial y se puede
deshacer con Cmd+Z. **Usar toda la imagen** solo elimina la selección de
muestreo; sigue respetando el margen de exclusión y conserva el revelado.


## Conservar la orientación al autoconvertir

La autoconversión en color y blanco y negro conserva la orientación previa:
giros de 90°, volteos horizontal/vertical y ángulo de enderezado. Aplica los
valores neutros al revelado y mantiene esos parámetros antes de invertir y
calcular los autoniveles. El botón **Restablecer foto** también conserva esa orientación.


## Selector de controles de niveles

El desplegable **Negros / Blancos / Tonos medios** muestra únicamente los
controles del ajuste elegido: tres canales en color o uno en blanco y negro.
Los valores de los otros grupos se conservan al cambiar la selección.
Elegir un grupo solo cambia la interfaz; no modifica el revelado ni añade
pasos al historial. Se conservan los degradados y los botones de restaurar.


## Borde compartido, temas y miniaturas del editor

- **Mantener borde para las siguientes fotos** recuerda el porcentaje para las
  fotos que se abran mientras esté marcado, incluidas las que ya tienen PP3.
  Se guarda como preferencia de la aplicación; el porcentaje aplicado sigue
  guardándose en el PP3 de cada foto. Cambiar el deslizador actualiza el valor
  recordado. Desmarcarlo deja de imponerlo a las siguientes fotos. El historial
  y los perfiles de la foto actual conservan su comportamiento habitual.
  Restablecer foto respeta el borde recordado si está marcado el check.
- Todos los temas incluidos importan los mismos degradados de niveles desde
  `themes/common/negative-levels.css`. Se elimina el texto de instrucciones
  situado encima de los botones de inversión.
- Al terminar una vista previa, el motor entrega sus píxeles y parámetros
  juntos. Se guarda una copia reducida para la miniatura del explorador y la
  tira de fotos, con los mismos colores y transformaciones que el editor.
  La copia se toma antes de que otro procesado sobrescriba la vista previa;
  se descartan entregas obsoletas y se invalida al cambiar el perfil.
  El recorte sigue representándose mediante la máscara habitual de miniatura.
  Estas copias se mantienen en memoria durante la sesión. Tras reiniciar,
  se vuelve al recorrido de miniaturas habitual hasta abrir cada foto.
  Una foto editada no utiliza el JPEG incrustado del RAW aunque la petición
  de miniatura no pase por la cola de mejora.

Validación de estos cambios: compilación de interfaz y CLI; pruebas unitarias
existentes de niveles; exportaciones CLI y persistencia PP3; ensayo GTK con
lectura/escritura de preferencias del borde, carga de los nueve temas,
comparación de píxeles y escala de la miniatura, invalidación al cambiar los
parámetros y entrega asíncrona que conserva los píxeles aunque cambie el búfer
original. Falta contrastar visualmente con los RAW concretos del usuario.


## Pipetas de neutralización

El selector y las pipetas siguen el orden **Negros → Tonos medios → Blancos**.
Las tres pipetas se sitúan entre Auto y el selector. Con la inversión en color
activada, elige una pipeta y haz clic en una zona que deba ser neutra. Se toma
una muestra de 9 × 9 píxeles originales alrededor del punto (limitada al borde
de la foto). Se utiliza el espacio de trabajo, después de la inversión y antes
de los niveles y del revelado posterior; no se toman colores de pantalla ni
se vuelve a invertir un resultado que ya estaba corregido.

La pipeta de negros modifica solo los tres puntos negros; la de medios,
solo los tres valores gamma; la de blancos, solo los tres puntos blancos.
Se busca un gris común próximo al brillo actual de la muestra dentro del
rango que permiten esos controles. No se fuerza la muestra a negro puro,
gris 50 % o blanco puro. Las zonas saturadas o sin solución válida se rechazan
sin modificar la foto, mostrando un aviso para elegir otra zona. La precisión
final corresponde a la de los deslizadores existentes.

Las curvas RGB, el balance u otras correcciones posteriores pueden volver a
introducir una dominante: las pipetas neutralizan en la etapa de niveles.
Los tres botones se desactivan en monocromo, con inversión desactivada y en
edición por lotes. El clic derecho cancela la pipeta. La selección de área y
las pipetas son modos excluyentes; cambiar de foto o de perfil los cancela.
Cada corrección constituye un paso de historial. Conserva el borde, el área y
los valores de restauración guardados por Auto; usa las claves PP3 de niveles
existentes y se guarda/reabre sin un formato nuevo.

Validación: pruebas matemáticas de neutralidad, grupos no modificados,
repetibilidad y muestras inválidas; ensayo GTK de botones, selector, cancelación,
un único evento de historial, restauración y PP3; muestreo real del motor en
una imagen de prueba, incluyendo giro de 90°, bordes y coordenadas inválidas.
También pasan las pruebas de exportación de negativos existentes.


## Deslizadores globales de niveles

En color, cada grupo (Negros, Tonos medios y Blancos) muestra un cuarto
deslizador **Global** debajo de Rojo, Verde y Azul. Desplaza los tres valores
por la misma cantidad desde su posición actual, conservando sus diferencias.
El movimiento se detiene para los tres cuando cualquiera alcanza un límite;
negros y blancos no se cruzan y el global no modifica otros grupos.
Los extremos aumentan hacia la derecha y oscurecen; los medios aumentan hacia
la derecha y aclaran, igual que los controles individuales.

El global indica un desplazamiento relativo: volver a cero recupera los
valores de partida. Una edición individual, una pipeta, Auto o una carga de
foto/perfil/historial vuelve a situar los globales en cero desde los nuevos
valores RGB. Cambiar el selector conserva los desplazamientos. Los resultados
se guardan en las claves RGB existentes del PP3; no hay un segundo ajuste en
el motor. Cada grupo global tiene su propio evento de historial. En monocromo
se conserva el único control existente.

Validación: compilación completa e instalación en `build/Release/MacOS`,
pruebas GTK de desplazamiento global, reversión, límites sin eventos vacíos,
reinicio relativo y visibilidad; regresiones de pipetas, pruebas matemáticas
y exportación CLI con persistencia PP3. La compilación nueva utiliza
`build-global-levels`; la comprobación visual con negativos reales queda pendiente.


## Balance de blancos automático mediante niveles

El botón **Balance de blancos automático**, situado debajo de Auto, iguala
el promedio RGB del positivo cambiando únicamente los tonos medios de los
tres canales. Conserva negros, blancos, el balance RAW y los valores guardados
por Auto. Utiliza los histogramas de la misma área o borde excluido y calcula
la media después de los niveles actuales; resuelve las gammas para conservar
el brillo medio ponderado dentro del intervalo alcanzable. No acumula
correcciones al repetirlo. Se guarda con las gammas existentes del PP3 y
produce un paso de historial. Está desactivado en monocromo, por lotes, sin
inversión o mientras espera un histograma válido. Si no hay solución, muestra
un aviso sin cambiar los niveles.

El método supone un promedio de escena neutro: una escena con un color
dominante puede necesitar una selección más representativa o una pipeta.
Las curvas posteriores pueden modificar la neutralidad obtenida.

Validación de esta ampliación: compilación completa de interfaz y CLI en
`build-auto-wb`, instalación en `build/Release/MacOS` y pruebas matemáticas
de medias RGB, repetibilidad y áreas vacías o recortadas. La comprobación
visual con negativos reales sigue pendiente.


## Optional Auto Levels protection

“Proteger altas luces y sombras” is off by default and is a metering policy,
implemented in the existing levels tables, not a second rendering pass. Apply Auto Levels after selecting it; it is also
copied into colour/B&W autoconversion. Unticking it changes future Auto requests,
not the endpoint values already applied to the photo; it also disables their protected tail shape. The preference is saved
with that photo's PP3 and participates in the ordinary history/profile mechanism.

Conventional Auto is unchanged, including 0.1% tails and nearest endpoint
quantisation. Protected Auto retains all occupied bins in the selected area,
uses outward endpoint rounding and maps the existing output controls through a
single RGB affine interval adjustment. A constant channel retains neutral input
levels. Protected tables use a C1 rational toe/shoulder outside the central 96% of the
normalised input range: `k²/(2k-x)` below `k=0.02` and
`1-k²/(x-1+2k)` above `1-k`. The middle stays exactly linear before the
existing gamma. Unlike clipping, these tails are strictly increasing for finite
inputs, including rare full-resolution values absent from the preview histogram.
There is no final-channel clamp and no additional per-pixel image pass. The shape
is baked into the cached tables only when protection and saved Auto levels are
both active. Extended-range samples use the same analytic transfer. Pipette
inversion, RGB Auto balance and Auto brightness use the matching protected maths. The output black/white controls and graph display the actual
saved margins; repeat Auto does not accumulate them. RGB balance and automatic
brightness meter those same output parameters.

The GUI requests one code value beyond the current shadow/highlight alert
thresholds. Default thresholds 8/253 produce output endpoints 9/255 and 252/255
in the existing gamma-encoded levels coordinates. Invalid/overlapping extreme
thresholds fall back to these defaults. Headless/Hotfolder conversion uses these
safe defaults. All channels share the output transform, retaining the relative
positions of any manually different output endpoints.

This protects the measured input range against clipping by the levels operation.
It does not recover sensor/source clipping or the classic inversion's existing
input-domain limits. The selected ROI defines the contrast measurement; the
protected tails also admit pixels outside that interval.
An extreme outlier can reduce the contrast of a strictly non-clipping stretch.
Later colour-space/gamut conversions, tone edits, sharpening and resampling can
still produce output clipping or alerts; protecting levels alone is not a promise
of zero clipping in every exported RGB channel. No new gamut filter is enabled implicitly. The soft tail shape is confined to the
explicitly protected Auto mode. The source inversion, scanner look and other tools remain
unchanged.

Validation and reproducible commands: `doc/classic-workflow-validation.md`.

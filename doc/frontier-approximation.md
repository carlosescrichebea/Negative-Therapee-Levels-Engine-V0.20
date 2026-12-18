# Frontier: primer prototipo de aspecto

En **Negativo: inversión y niveles RGB → Color → Aspecto de escáner**, activar
**Activar** permite aplicar el aspecto elegido en el selector, que actualmente
ofrece **Frontier**. La intensidad inicial es 25 %; probar 25,
50 y 100 y comparar desactivando la casilla. A 0 % no cambia ningún píxel.
Se puede deshacer y guardar en el PP3. Se conservan los niveles y el balance RAW.
La simulación se omite en blanco y negro. La herramienta manual permanece en
Color, con su casilla de activación y deslizador de intensidad.

En **Ajustes automáticos**, **Aspecto de escáner** es una casilla independiente:
marcarla no cambia la imagen al instante. Durante el primer positivado con
autoniveles o autoconversión en color, activa el aspecto seleccionado con su
intensidad predeterminada (Frontier al 25 %).
Una inversión manual seguida de los primeros autoniveles también admite esta
aplicación. Después se conserva cualquier modificación manual de la activación
o la intensidad; repetir Auto no vuelve a imponer el valor predeterminado.
Las fotos ya positivadas conservan su aspecto, incluso al autoconvertirlas otra
vez. Desmarcar la casilla automática no desactiva un efecto ya aplicado: para
ello se utiliza la herramienta manual. En blanco y negro se omite la aplicación.

**Mantener** recuerda esta nueva casilla junto con brillo y balance RGB para
las siguientes fotos sin convertir. No recuerda la intensidad manual.
La preferencia global es `GUI/NegativeLevelsRememberedFrontier`, y la elección
por foto se guarda como `Negative Levels/AutoFrontier`. La elegibilidad de la
primera conversión solo se conserva durante esa edición, no se exporta al PP3.
Los perfiles anteriores mantienen sus valores de activación e intensidad;
la nueva casilla automática queda desactivada si no tenían esa clave.

## Qué aproxima

Este prototipo aproxima **la respuesta tonal y las dominantes de los neutros**
de la imagen aportada por el usuario, titulada
`Trichroma IT8 colour target on Kodak Portra 400 - Frontier SP-500 - V2.jpg`.
No reproduce toda la respuesta cromática de un Frontier ni permite separar
película, exposición, revelado, escáner y ajustes aplicados a ese JPEG.

La muestra tiene 403 × 273 píxeles, 8 bits y carece de perfil ICC incrustado.
Se asume sRGB. Los colores de su carta están distribuidos de otra forma que
los de la referencia pública elegida: **no se han emparejado esos parches ni
calculado una matriz/3D LUT a partir de correspondencias inventadas**.

Se utilizan únicamente las 24 casillas ordenadas de la escala de grises inferior.
Sus RGB se estiman con la mediana de zonas centrales de 7 × 5 píxeles. Como eje
de entrada se emplea la luminancia Y de GS0–GS23 de la referencia pública
**Wolf Faust Testscan1-5**, una carta **Velvia 100F diferente**. Su uso es una
hipótesis de trabajo, no las mediciones reales de la carta del usuario.

Fuente de las mediciones y condiciones del banco de pruebas:
[Wolf Faust: ICC Profiler and color scanner test data](https://www.colorreference.de/testdata/index.html).
Archivo de referencia: [testscan1.zip](https://www.colorreference.de/testdata/testscan1.zip),
miembro `Testscan1-5.txt`, creado el 2 de julio de 2006, material RVP 100F.
El autor ofrece estos datos para desarrollar y probar herramientas de perfilado.
No se redistribuyen la fotografía ni el archivo completo de mediciones; el
programa incorpora únicamente las curvas derivadas y su procedencia.

Los extremos de entrada y salida se normalizan para conservar negro y blanco.
Se corrige la monotonía de cada canal y se interpola suavemente con pendientes
monótonas. Las tres curvas se tabulan a 257 puntos. Este primer modelo es
separable por canal: puede cambiar contraste y dominantes según el tono, pero
no modela de forma independiente pieles, vegetación y demás matices.

## Integración en el motor

Se aplica después de la inversión y los niveles, antes del revelado tonal
posterior, en vista previa, detalle, miniaturas y exportación. Los valores se
convierten del espacio de trabajo a sRGB lineal, se evalúan las curvas en sRGB
con gamma y se mezcla el cambio en luz lineal. La diferencia se convierte de
vuelta al espacio de trabajo. Los residuos fuera de la gama sRGB se conservan;
no se recorta toda la imagen al espacio sRGB para evaluar el aspecto.

El histograma de Auto permanece anterior al efecto. El brillo y el balance RGB
automáticos no intentan neutralizar o compensar el aspecto. Los ajustes
posteriores de Exposición y curvas siguen actuando sobre el resultado.

Claves PP3 en `Negative Levels`: `FrontierEnabled` (false por defecto) y
`FrontierStrength` (25 por defecto, rango 0–100). La autoconversión conserva la
selección de esta foto; Restablecer foto vuelve a desactivarla. Los perfiles
anteriores mantienen exactamente su recorrido de renderizado desactivado.

## Reproducir las curvas

`tools/build_frontier_approximation.py` utiliza solo la biblioteca estándar de
Python. Recibe un BMP de 24 bits de la muestra, el ZIP de referencia y el nombre
de la cabecera de salida. El recorte de muestreo está definido para esta imagen
concreta; no es un detector general de cartas IT8. La cabecera generada contiene
los hashes del BMP y del texto de referencia para identificar los datos.

En macOS se puede generar el BMP con `sips -s format bmp imagen.jpg --out imagen.bmp`.
Después:

```sh
python3 tools/build_frontier_approximation.py imagen.bmp testscan1.zip rtengine/frontierapproximation.h
```

## Validación y siguiente paso

`tools/test_frontier_approximation.cc` verifica curvas finitas, monótonas y
extremos. `tools/test_frontier_ui.cc` comprueba activación opcional, intensidad,
conservación de niveles/balance RAW, PP3/perfiles parciales y monocromo/lotes.
La prueba CLI de niveles comprueba identidad al desactivar o usar 0 %, mezcla
de intensidades, reapertura y omisión en monocromo. También compara la salida
en sRGB y ProPhoto sobre una rampa de prueba.

`tools/test_frontier_auto_ui.cc` verifica controles manuales y automáticos
independientes, primer positivado, valor predeterminado, notificación única,
protección de imágenes existentes, conservación de ediciones manuales,
monocromo, compatibilidad PP3 y persistencia de Mantener.

Esto valida la integración, no la fidelidad al Frontier. El siguiente paso es
evaluar negativos reales (pieles, cielo, vegetación, sombras e iluminación
cálida) a varias intensidades. Para ajustar el color con mayor fundamento
hacen falta pares del mismo fotograma/carta procesados por nuestro flujo y por
el Frontier, con perfiles de color conocidos y resolución suficiente.

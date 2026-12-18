# Balance RAW en la inversión de negativos

El módulo incorpora tres contadores editables, situados entre sus botones de color:

| Pareja | Valor negativo | Valor positivo | Un paso |
|---|---|---|---|
| Amarillo — Azul | Hacia amarillo | Hacia azul | 50 K en la temperatura RAW |
| Verde — Magenta | Hacia verde | Hacia magenta | 0,02 en el ajuste verde RAW |
| Rojo — Cian | Hacia rojo | Hacia cian | 0,02 en el equilibrio azul/rojo RAW |

Los colores indican el sentido de la corrección en el positivo invertido. Cada
pulsación mueve un paso; se puede escribir directamente un desplazamiento entero.
Los contadores no muestran botones «+» y «−»: los botones de color realizan esos
incrementos. Cada pareja tiene su propio botón de restablecimiento, que pone su
contador a cero conservando los desplazamientos de las otras dos parejas.
La escritura se confirma con Intro o al salir del campo. Los valores enteros se
limitan al rango del balance RAW; un texto inválido recupera el valor anterior.
Los tres valores se calculan siempre respecto a la misma referencia, evitando
acumulaciones de error. Sus límites respetan los del balance de blancos RAW.

**Restablecer balance RAW** devuelve los contadores a cero y recupera la referencia:

- **Autoconvertir negativo a color:** el balance que establece el cálculo automático,
  capturado cuando termina, no sus valores provisionales.
- **Invertir imagen:** el balance completo que había inmediatamente antes de invertir,
  incluido su método y si estaba activado.

El restablecimiento conserva la inversión, los niveles RGB, el área de Auto, el borde,
la orientación y los demás ajustes. La referencia y los contadores se guardan en el
perfil `.pp3`, y se restauran con el historial o al reabrir la foto.

Los perfiles anteriores siguen siendo compatibles. Si no tienen una referencia
guardada, la primera edición mediante estos controles toma como cero el balance
actual. Volver a invertir o autoconvertir establece una nueva referencia según la
regla correspondiente. No se puede recuperar de un perfil antiguo un balance previo
que nunca se guardó.

Durante el cálculo automático los controles esperan a su resultado. El módulo
mantiene desactivada la edición por lotes, como antes.

## Comprobaciones

`tools/test_negative_raw_wb_ui.cc` comprueba los botones, la escritura directa,
los límites, ambas referencias, el restablecimiento, los perfiles completos y
parciales, la conservación de niveles y orientación, y la captura tras un cálculo
asíncrono real del motor. Se enlaza con los objetos GUI salvo `main.cc.o` y recibe
el directorio de recursos y un nombre temporal de perfil.

`tools/test_color_sliders_ui.cc` comprueba los degradados con los nueve temas
incluidos, el cambio de tema en la misma sesión y los valores numéricos.

La lista completa de controles está en [color-slider-changes.md](color-slider-changes.md).

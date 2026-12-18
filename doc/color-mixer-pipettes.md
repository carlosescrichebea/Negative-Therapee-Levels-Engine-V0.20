# Pipetas del mezclador de color

El mezclador incorpora tres herramientas de ajuste sobre la fotografía:
**Tono**, **Saturación** y **Luminosidad**.

1. Activa el mezclador y pulsa una de las tres pipetas.
2. Sitúa el cursor sobre una zona con color. El texto del panel indica las
   familias que se van a ajustar.
3. Haz clic y arrastra verticalmente, sin pulsar Ctrl. Arriba aumenta el valor
   y abajo lo reduce. Mantén Mayús para un movimiento diez veces más fino.
4. Suelta para confirmar el último valor. La pipeta permanece activa para
   ajustar otra zona; pulsa de nuevo su botón o elige otra herramienta para salir.

El ajuste afecta a esa gama de colores en toda la imagen, igual que los
correspondientes deslizadores. Una muestra entre dos familias modifica ambas
proporcionalmente. La gama se fija al hacer clic y se mantiene durante el gesto,
aunque el cursor pase sobre otros colores. Los valores respetan el intervalo
−100…100 y permiten retroceder al llegar al límite.

La selección da más peso a Verde en los verdes amarillentos de follaje, con una
transición continua desde aproximadamente 80°; el amarillo puro y el verde puro
conservan su selección. La muestra de estas pipetas es de 3 × 3 píxeles de la
previsualización, para reducir la mezcla con fondos de otro color. El rectángulo
visible coincide con esa muestra. Las pipetas antiguas de las curvas mantienen
su área de 8 × 8 píxeles.

Las muestras grises, negras, no disponibles o no finitas no cambian los ajustes.
La luminosidad conserva el procesamiento del mezclador existente, basado en el
valor HSV. No se introduce una fórmula HSL nueva.

## Compatibilidad

Se utilizan las mismas curvas HSV que los deslizadores: los perfiles `.pp3`,
el historial y los ajustes anteriores siguen siendo compatibles. Las curvas
personalizadas se conservan. Si una curva no puede expresarse con los ocho
colores del mezclador, se desactiva únicamente su pipeta, como ocurre con su
deslizador. Las otras dos siguen disponibles.

Los nuevos ajustes del mezclador calculan las familias de color con una referencia
sRGB codificada. Antes se usaban directamente los RGB lineales del espacio de
trabajo: con ProPhoto, por ejemplo, un verde visible de tono 93° podía caer en
89° y clasificarse como amarillo. La pipeta y el procesamiento utilizan ahora
la misma referencia, tanto en imágenes positivas como después de invertir un
negativo. La conversión conserva valores negativos y superiores al blanco;
no recorta el espacio de trabajo a la gama sRGB.

La muestra RGB procede del punto anterior a las curvas HSV, después de la
saturación general. Para Saturación y Luminosidad se tiene en cuenta el
cambio de tono, porque el motor evalúa esas dos curvas después de él.

El modelo se guarda como `ColorManaged` en el grupo `HSV Equalizer` del `.pp3`.
Los perfiles anteriores sin esa clave se abren con el modelo original, para
conservar su aspecto. Al realizar una nueva corrección con las pipetas o los
deslizadores, si las tres curvas corresponden al mezclador de ocho colores,
se utiliza el modelo corregido conservando los valores de las familias. Esto
puede cambiar el efecto de los ajustes anteriores al pasar al nuevo modelo.
Activar una pipeta sin arrastrar no cambia el modelo ni los ajustes. Las curvas
personalizadas de perfiles antiguos conservan su modelo original; Restablecer
inicia el mezclador con la referencia nueva.

Cambiar de foto o cargar un perfil termina la interacción y cancela las
notificaciones pendientes. El modo por lotes mantiene estas herramientas
desactivadas. Las pipetas de las curvas existentes conservan Ctrl+arrastre.

## Respuesta y pruebas

Los controles del panel responden durante el arrastre. Las notificaciones al
motor se agrupan con un retardo de 40 ms y una espera máxima de 80 ms; soltar el
botón confirma inmediatamente el último cambio. El búfer de muestreo solo se
necesita mientras está activa una pipeta.

`tools/test_colormixer_pipettes_ui.cc` comprueba:

- Los tres canales, clic sin Ctrl, ajuste fino, límites y reversibilidad.
- La gama fija, familias vecinas, el paso entre magenta y rojo y muestras inválidas.
- Perfiles, curvas personalizadas, cambio de herramienta, cancelación y edición por lotes.
- La previsualización real: el búfer se rellena antes de los ajustes HSV y los
  tres canales modifican los píxeles de salida.
- El gesto completo a través de `CropWindow`, incluido un clic sin movimiento
  previo del ratón, la conservación de la posición de la foto y el Ctrl+arrastre
  de las pipetas antiguas.

Se enlaza con los objetos de la aplicación salvo `main.cc.o` y recibe el
directorio de recursos y un nombre temporal `.pp3`. Guarda también una captura
del panel. `tools/test_colormixer_ui.cc` mantiene las comprobaciones anteriores
de deslizadores, perfiles, periodicidad y curvas personalizadas.

`tools/test_colormixer_space.cc` comprueba la detección del verde, la
independencia del perfil de trabajo (sRGB, ProPhoto, Adobe RGB y Rec2020), la
conversión de valores fuera de gama y la persistencia del modelo en perfiles
completos y parciales. La prueba de pipetas reproduce la clasificación anterior
como amarillo con un negativo sintético positivado por el motor y verifica que
los tres ajustes seleccionan Verde y modifican la previsualización. También
comprueba la transición de verdes amarillentos, la selección de un parche verde
sobre fondo amarillo con las dos áreas de muestreo y que los iconos se sitúan
a la izquierda de sus etiquetas.

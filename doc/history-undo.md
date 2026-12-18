# Revisión de deshacer y rehacer

1 de diciembre de 2026.

## Causa y alcance

`History::procParamsChanged()` sustituía la última entrada cuando recibía el
mismo `ProcEvent`. Esto agrupaba todos los cambios consecutivos de un control,
aunque el usuario hubiera soltado el ratón y comenzado otro ajuste. En el
mezclador de color era especialmente visible porque tono, saturación,
luminosidad y las ocho familias de color comparten un evento.

La misma regla afectaba a los deslizadores compartidos, las curvas nativas,
los selectores de umbral y los ajustes repetidos mediante botones o pipetas.
Las curvas de puntos nuevas y los trazos del pincel corrector ya tenían una
excepción específica para registrar cada operación terminada.

## Corrección compartida

- `historygesture.h` identifica las interacciones en la entrada GDK, antes de
  entregarla a GTK: un arrastre mantiene su identidad desde la pulsación hasta
  soltar; la siguiente pulsación inicia otra operación. Las teclas modificadoras
  durante el arrastre conservan esa identidad. La repetición de una tecla
  mantenida se agrupa hasta soltarla.
- Los eventos continuos de un trackpad se agrupan hasta su marcador de fin,
  con un límite de inactividad de 250 ms para los dispositivos que no lo emitan.
  Los pasos discretos de rueda siguen siendo operaciones independientes.
- `DelayedCall`, `DelayedConnection`, `IdleRegister` y el temporizador de los
  umbrales conservan el identificador de la entrada que los programó. Los hilos
  de procesamiento no heredan la interacción del hilo gráfico.
- El historial sólo fusiona notificaciones del mismo evento y de la misma
  interacción. Sin identificador, los cambios se registran por separado. Tras
  deshacer, una edición real crea una rama nueva. Una notificación redundante
  del mismo evento, sin cambios de parámetros, conserva Rehacer.
- Se conserva la finalización asíncrona de la autoconversión en su entrada
  inicial, así como las excepciones existentes de curvas de puntos y pincel.
- No se modifican los cálculos de imagen ni el formato PP3. Los movimientos
  intermedios de un arrastre no generan copias adicionales en el historial.
  La comparación de perfiles para descartar cambios vacíos se hace al comenzar
  una operación, sin añadir esa comparación a cada actualización de un arrastre.

## Validación

`python3 tools/run_hotfolder_tests.py --tests history point-curves spot-brush
levels negative-area filmnegative auto-settings raw-wb-rebase ui`

Las pruebas usan el historial y los controles reales:

- Cola GDK y entrega de eventos a GTK, con dos arrastres independientes.
- Mezclador de color: tono, saturación, luminosidad, cambio de familia y dos
  ajustes consecutivos con pipeta sobre la foto; Deshacer, Rehacer y una edición
  nueva después de deshacer.
- Mezclador de canales nativo: dos controles que comparten evento, incluidos
  sus deslizadores logarítmicos, y un clic sin cambio que conserva Rehacer.
- Curvas RGB nativas: arrastres consecutivos del mismo punto.
- Umbral de nitidez: actualizaciones diferidas y dos ajustes independientes.
- Continuidad de la rueda, teclado, identidad de notificaciones diferidas,
  finalización de la autoconversión y regresiones de curvas de puntos,
  pincel, niveles, áreas, película negativa, automatismos, balance RAW y editor.

Validación ejecutada en macOS arm64. La implementación usa eventos GDK
compartidos por las plataformas; no se han ejecutado binarios Windows o Linux.

# Finalización común de arrastres

`PointerInteraction` complementa la entrega normal de GTK para rangos
(deslizadores y barras de desplazamiento), campos numéricos, divisores y áreas
de dibujo: controles 2D, niveles, curvas clásicas y de puntos, ruedas, rejillas
de color, selectores de umbral y herramientas de arrastre sobre la imagen.

## Origen del problema

Los controles almacenan estados locales como `dragging`, `buttonPressed`,
`active` o `dragMode`. Sus manejadores de liberación finalizan la interacción,
cancelan avisos diferidos y confirman el último ajuste. Si la liberación no
llega al widget, esos estados pueden continuar activos. Limpiar únicamente
la identidad del gesto en el historial no cierra el control.

## Gestión compartida

El despachador conserva la identidad de `HistoryGesture` y permite a GTK
entregar primero los eventos normales. Un único observador de la señal
genérica `GtkWidget::event` registra el control que recibió la pulsación,
incluidas las curvas clásicas que consumen esa señal directamente.

Si una liberación global no llega al control original, se le entrega una sola
liberación final. Se utiliza la última posición que recibió el propio control,
evitando aplicar coordenadas de otra ventana. Los movimientos posteriores
sin el botón pulsado también finalizan una interacción huérfana antes de
procesar ese movimiento.

La pérdida de foco/activación de la ventana, la rotura del grab y la
ocultación/destrucción del propietario finalizan la interacción por la misma
ruta. Se conserva el último valor seleccionado; no se revierte al valor previo
al arrastre. Las referencias débiles y la separación del registro antes de
entregar la liberación permiten ocultar o destruir controles desde sus
propios manejadores sin dejar punteros inválidos.

No se añaden sondeos, temporizadores periódicos ni procesado de imagen. Los
botones de GTK y las fuentes nativas de arrastrar y soltar conservan su
gestión de activación. Los botones ligeros dibujados dentro de un canvas
limpian su pulsación sin ejecutar acciones al recibir una liberación de
recuperación. Los callbacks existentes de cada control siguen
confirmando valores y cancelando sus propias previsualizaciones diferidas.

La instalación se hace al iniciar GTK y también se garantiza desde History
para los editores y las pruebas. No se modifica la lógica de color ni los PP3.

## Validación

`python3 tools/run_hotfolder_tests.py --tests pointer-lifecycle` verifica:

- Liberación en otra ventana, sin duplicar la liberación normal.
- Continuidad al salir del control mientras sigue pulsado el botón.
- Recuperación ante un movimiento sin el botón y sin liberación previa.
- Pérdida de foco, rotura de grab, ocultación y destrucción del propietario.
- Fin de avisos diferidos y conservación del último valor seleccionado.
- Deslizadores, controles 2D, curvas clásicas y de puntos, niveles y rueda.
- Un solo paso de historial al confirmar el ajuste y botones sin activación
  involuntaria.

Las suites existentes de historial, niveles, positivado, curvas, área editable,
pincel y navegación del editor comprueban las interacciones normales.

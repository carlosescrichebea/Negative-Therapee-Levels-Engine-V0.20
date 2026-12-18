# Color de copia

La pestaña **Positivado** incluye **Color de copia**, entre Tono de copia y
Curvas de puntos. Utiliza el mismo componente `TonePad`, tamaño, punto,
arrastre, teclado, restablecimiento y actualización diferida que Tono de copia.

El gráfico tiene centro blanco y cuatro esquinas:

| Esquina | Color |
| --- | --- |
| Superior izquierda | Amarillo |
| Inferior derecha | Azul |
| Superior derecha | Verde |
| Inferior izquierda | Magenta |

Los colores complementarios se enfrentan en las diagonales. El degradado usa
cuatro parches continuos de Cairo con un centro blanco compartido. Temperatura
y matiz se muestran como coordenadas relativas, no como grados Kelvin del RAW.

El selector comparte la selección de **Salida y controles por canal**: Negros,
Medios y Blancos. Arranca en medios; cambiar de grupo no modifica la imagen ni
sobrescribe los otros grupos. Las posiciones se reconstruyen a partir de sus
tres valores RGB. Estos valores ya se guardan en los PP3, perfiles e historial.

El doble clic, Inicio o **Restablecer este rango** recuperan los últimos
autoniveles RGB del grupo seleccionado en Negros y Blancos. El punto vuelve a
la posición que representan esos valores, que puede estar fuera del centro;
no se igualan los tres canales ni se recalculan los autoniveles. Si la foto no
tiene autoniveles guardados, se recuperan negros 0 o blancos 1.

En Medios se conserva el comportamiento de neutralizar el balance, igualando
los tres canales y conservando su componente común en la medida permitida por
sus límites. Los otros rangos y puntos de salida no se modifican. Si un extremo
opuesto editado impide recuperar un valor automático, se respeta ese extremo
y se limita el valor restaurado para mantener negro < blanco.

## Una sola corrección

La varita situada a la izquierda de Restablecer ejecuta el **Balance RGB
automático** original. Selecciona Medios en los dos selectores vinculados,
porque ese algoritmo ajusta gamma; no hace otro balance específico de negros
o blancos. El punto y los deslizadores muestran inmediatamente los nuevos
valores y permiten continuar el ajuste manual. La acción no modifica el
check de balance automático ni los otros ajustes automáticos.

Ambas herramientas 2D comparten la misma fila de acciones, icono de varita,
tamaño y posición del botón automático, con sus tooltips correspondientes.
La varita de color se habilita con inversión en color e histograma válido.

`NegativeLevels` es la única fuente de parámetros y escritura de PP3.
`PrintColor::write` no escribe parámetros. El gráfico modifica solamente uno de
los grupos `black`, `gamma` o `white`; no añade una etapa de procesado ni aplica
otra corrección sobre la imagen. Se desactiva en blanco y negro, sin inversión
activa y en edición por lotes, como los controles RGB originales.

La conversión de coordenadas usa `-black`, `log2(gamma)` o `-white`, respectivamente,
para mantener consistente el sentido de adición de color. Separa dos componentes
cromáticas de la componente común ponderada RGB (0,2126 / 0,7152 / 0,0722).
Mantiene la componente común si hay margen; si un canal alcanza su límite, la
desplaza lo mínimo necesario. Si no caben los tres canales, reduce la amplitud
cromática sin cruzar los puntos de negro y blanco. La precisión final es la de
los deslizadores originales. El área visual amplía su escala cuando se cargan
o introducen manualmente diferencias RGB mayores, sin cambiar esos valores.

**Límite importante:** estos grupos son puntos de entrada y gamma, no máscaras
tonales independientes ni una transformación con luminancia constante por píxel.
Heredan las transiciones continuas de los niveles existentes, incluidos sus
recortes intencionados. Conservar su componente común reduce cambios de tono,
pero no garantiza brillo, contraste o saturación visuales idénticos: las
correcciones intensas y los extremos de negros/blancos pueden modificarlos.
Los parámetros globales de brillo, contraste y saturación permanecen intactos.

Las previsualizaciones del arrastre no añaden filas al historial; al soltar se
registra un solo ajuste. Cargar otro perfil/foto cancela avisos pendientes; un
cambio de grupo termina la edición pendiente antes de presentar el nuevo grupo.

Durante el arrastre, el ratón conserva el control del punto. Las notificaciones
de histograma y previsualizaciones anteriores no pueden recolocarlo ni cancelar
el gesto mientras espera la siguiente actualización de RGB. Al soltar, vuelve
a sincronizarse con la precisión de los deslizadores nativos.

## Validación

`python3 tools/run_hotfolder_tests.py --tests print-color` cubre colores y
coordenadas inversas, límites y separación de componente común, sincronización
RGB y de selector, rangos independientes, historial, PP3, cambio de foto, B/N,
desactivación, Favoritos y movimientos finos por teclado. Procesa una imagen
flotante real con el motor y comprueba que los parámetros obtenidos con el
gráfico producen exactamente los mismos píxeles que los niveles RGB nativos.

Las pruebas `print-tone`, `levels`, `auto-settings`, `point-curves` y `ui`
comprueban las regresiones de las herramientas relacionadas.

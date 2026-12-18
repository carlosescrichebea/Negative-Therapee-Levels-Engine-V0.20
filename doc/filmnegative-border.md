# Excluir borde en la herramienta nativa Negativo de película

El panel agrupa los controles en **Área de referencia**, **Positivado**,
**Salida y balance** y **Niveles del positivo**, siguiendo los separadores del
tema activo. Los cuatro grupos tienen iconos, con el mismo estilo que
el panel de inversión y niveles RGB. **Calibración de la película** despliega los exponentes y el RGB de
entrada. **Controles numéricos**, bajo el histograma, despliega los mismos niveles
que manejan sus triángulos, en orden negros, gamma y blancos. Ambos apartados
empiezan plegados para reducir la altura del panel; plegarlos no cambia valores.
Sus títulos y controles se muestran sin un marco adicional al desplegarlos.
**Autoniveles** y **Restablecer** comparten una fila bajo la gráfica. Los
manejadores muestran su nombre y valor al pasar el cursor, y el valor sobre
la gráfica durante el arrastre. Esta presentación no altera el procesamiento
ni los parámetros guardados.
El estado del área aparece en la ayuda del botón al pasar el cursor,
sin una línea descriptiva permanente.

El control **Excluir borde por lado (%)** admite 0–49 %, en pasos de 0,1 %.
Excluye ese porcentaje del ancho por izquierda y derecha y del alto por arriba y
abajo del cálculo de las medianas que sirven como referencia de entrada.
La inversión se aplica a toda la imagen, sin recortarla.

El valor inicial es 20 %, igual al margen fijo que usaba la herramienta nativa.
Los perfiles sin la nueva clave conservan ese comportamiento. Los modos antiguos
V1 y V2 mantienen sus cálculos originales hasta que se cambia el borde.

Mover el control solicita una nueva referencia automática, sustituyendo cualquier
referencia elegida con la pipeta. Conserva los exponentes, el nivel y el balance
de salida. Después se puede volver a usar la pipeta de referencia normalmente.
El valor se guarda como `Film Negative/Border` en el PP3, con soporte para
historial y edición por lotes. Es independiente del borde de nuestra herramienta
Invertir negativo/Niveles.

Prueba de integración con una imagen sintética y un borde de portanegativos:

```
python3 tools/test_filmnegative_border_pipeline.py build/Release/MacOS/rawtherapee-cli
```

## Selección manual de área

**Seleccionar área de referencia** permite arrastrar un rectángulo sobre la foto. La referencia
se vuelve a calcular con las medianas de esa zona. Mientras haya un área manual,
el control de borde queda deshabilitado: el rectángulo sustituye al margen.
**Usar exclusión de bordes** elimina la selección y vuelve al porcentaje de borde
conservado. Ninguna de estas operaciones recorta la foto.

Activar la selección no dibuja el margen porcentual: se espera a que se dibuje
un rectángulo, o se muestra la selección manual ya existente. El área exterior
queda oscurecida. Hay ocho manejadores para esquinas y lados; **Alt** permite
redimensionar desde el centro. El interior muestra un cursor de mano y se puede
arrastrar para desplazar el área conservando su tamaño.

El arrastre admite cualquier dirección, limita el rectángulo a la imagen y no
confirma selecciones sin tamaño. Solo confirma el ajuste al soltar el ratón.
El botón derecho cancela el arrastre y sale del modo de selección.
Las pipetas, el ojo y el selector manual son modos excluyentes.

El **ojo** junto al porcentaje muestra el área efectiva con los mismos
manejadores, mano y oscurecimiento. Si se edita, la posición queda guardada solo
para esa foto y el porcentaje sigue escalando el rectángulo alrededor de su
centro. Se guarda `Film Negative/AreaFollowsBorder` para distinguir este caso de
una selección manual que sustituye el porcentaje. Volver a un porcentaje anterior
recupera el tamaño previo sin acumular redondeos de píxeles. **Mantener borde**
recuerda únicamente el porcentaje para fotos nuevas, con una preferencia
independiente de la otra herramienta de inversión. No copia el rectángulo.

El área se guarda con coordenadas relativas en `Film Negative/Area0` a `Area3`
(izquierda, arriba, derecha, abajo), de modo que sirve para distintas resoluciones
de previsualización y para exportación. El valor por defecto es toda la imagen;
las coordenadas inválidas vuelven a ese valor. La selección interactiva se hace
por foto; los perfiles parciales pueden copiar el área como un ajuste independiente.

## Autoniveles del positivo

La sección **Niveles del positivo** incluye una gráfica encima de **Autoniveles**.
Su histograma gris representa la luminosidad del positivo dentro del área de
referencia, antes de aplicar los propios niveles. Reutiliza la previsualización
procesada, sin abrir otra copia del RAW. Los manejadores inferiores de negros,
medios y blancos controlan los mismos tres valores que los deslizadores. Las
líneas unen los manejadores con su salida; los medios superiores editan la misma
gamma. Los extremos superiores de salida permanecen fijos en 0 y 1, porque la
herramienta nativa no dispone de niveles de salida independientes.

El doble clic sobre un manejador editable recupera su valor automático para el
área actual. Conserva los otros niveles manuales, limitando el extremo restaurado
si fuera necesario para que negros y blancos no se crucen.

La sección también incluye **Autoniveles**, los controles **Negros**,
**Blancos** y **Brillo (gamma)** y **Restablecer niveles**. Los valores iniciales
(0, 1, 1) dejan intacto el resultado de la herramienta nativa y de los perfiles
anteriores. Se aplican después de la inversión y de la conversión al espacio de
trabajo, antes de exposición y curvas, en previsualización, detalle, miniaturas
y exportación.

Autoniveles mide la luminosidad del positivo, descartando el 0,1 % de muestras
de cada extremo. Estira el rango restante y, si la mediana queda por debajo de
0,5, levanta los tonos medios con gamma (hasta 4). Si la zona es uniforme o no
hay muestras válidas, conserva los ajustes anteriores e informa en el panel.
Usa el área manual si existe; en su defecto utiliza la exclusión de bordes.
La estimación utiliza una muestra de hasta 1600 píxeles por lado mayor, por lo
que puede haber pequeñas diferencias respecto a los percentiles de resolución
completa.

La corrección modifica la luminosidad y multiplica los tres canales por la misma
ganancia lineal por píxel. Conserva sus proporciones RGB, sin normalizar los
canales por separado ni alterar los exponentes o el balance nativos. Las luces
saturadas pueden alcanzar los límites de la gama de salida al aclararlas.

El botón es una operación puntual: repetirlo con la misma imagen y selección
no acumula correcciones. Tras cambiar área, borde, inversión o balance, se puede
volver a pulsar para adaptar los niveles. **Restablecer niveles** recupera 0, 1, 1
sin cambiar el resto de la conversión. Los valores se guardan en
`Film Negative/LevelBlack`, `LevelWhite` y `LevelGamma` y se pueden copiar juntos
mediante un perfil parcial. Los botones automáticos se deshabilitan en edición
por lotes, donde los niveles se pueden ajustar con los deslizadores.

La prueba `tools/test_filmnegative_border_ui.cc` cubre los botones, el historial,
la persistencia, los perfiles parciales y la estimación real con el procesador
nativo, incluida su repetibilidad, el área, el borde y el giro. También verifica
que la corrección aumenta la luminosidad conservando las proporciones RGB.
Comprueba además la mano, el ojo, los lados y esquinas, Alt, la cancelación,
la escala por porcentaje, el borde recordado independiente y los eventos reales
del ratón en la gráfica, incluido el doble clic y los extremos de salida fijos.
Se ejecuta con una sesión gráfica y una compilación Ninja ya instalada:

```
python3 tools/run_hotfolder_tests.py --tests filmnegative
```

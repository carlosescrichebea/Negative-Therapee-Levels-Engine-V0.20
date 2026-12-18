# Manual de Negative Therapee Levels Engine V0.20

Negative Therapee Levels Engine V0.20 es una edición de RawTherapee 5.13 para revelar RAW y positivar negativos digitalizados. Puedes usarla para convertir una fotografía, revisar distintas versiones de un mismo RAW y procesar las capturas a medida que llegan desde una cámara conectada.

## Contenido

- [Positivar un negativo](#positivar-un-negativo)
- [Ajustar el positivo](#ajustar-el-positivo)
- [Mejoras generales de RawTherapee](#mejoras-generales-de-rawtherapee)
  - [Revelar y retocar](#revelar-y-retocar)
  - [Comparar y gestionar versiones](#comparar-y-gestionar-versiones)
  - [Capturar con Hotfolder](#capturar-con-hotfolder)
  - [Exportar JPG y usar la cola](#exportar-jpg-y-usar-la-cola)
- [Rendimiento, compatibilidad y pruebas](#rendimiento-compatibilidad-y-pruebas)

## Positivar un negativo

1. Abre un RAW y entra en **Positivado** mediante el icono de película o con **Alt+N** (**Opción+N** en macOS).
2. En **Área de análisis**, usa la exclusión de borde para dejar fuera el marco de película. Para una zona asimétrica, pulsa **Seleccionar área de autoniveles** y dibuja un rectángulo. Arrastra su interior para moverlo, los laterales o esquinas para cambiar su tamaño y mantén **Alt/Opción** para redimensionar desde el centro. **Previsualizar área** permite ver y editar el área. El rectángulo define qué píxeles se miden y la imagen se exporta con el recorte que hayas definido en el editor.
3. En **Ajustes automáticos**, elige las correcciones que deben acompañar a la conversión. **Marcar todo** cambia el conjunto y **Mantener** lo recuerda para las próximas fotos sin convertir. **Mantener borde para las siguientes fotos** recuerda el porcentaje del deslizador. Una selección dibujada o un borde retocado en la imagen sólo se guarda para esa foto.
4. Pulsa **Color** o **B/N** para autoconvertir. El programa parte del revelado neutro, conserva la rotación, los volteos, el enderezado y el área de análisis, y calcula los niveles del positivo. **Inversión manual** permite partir de los ajustes actuales. Tanto en color como en B/N, la inversión manual deja lineal la primera curva de Exposición y desactiva la coincidencia automática con el histograma.
5. Si cambias el área de análisis después de convertir, pulsa **Autoniveles** para volver a medirla. **Usar exclusión de bordes** retira el rectángulo y vuelve a medir sobre la imagen con el borde configurado al aplicar Auto. **Restablecer foto** aplica un perfil neutro y conserva la orientación. Puedes deshacerlo desde el historial.

### Ajustes automáticos

| Opción | Qué hace |
| --- | --- |
| **Proteger altas luces** y **Proteger sombras** | Cada extremo se puede proteger por separado. Auto usa toda la extensión del histograma del área en el extremo elegido y añade un margen de salida RGB. Cada extremo sin protección usa el cálculo por percentiles. Ambas opciones empiezan desactivadas. El control combinado de niveles muestra un estado parcial si sólo está activada una. |
| **Balance RGB automático** | Ajusta la gamma por canal suponiendo un promedio neutro en el área medida. Actúa en color, después de calcular los extremos y antes del brillo. Con dominantes intencionadas, puedes elegir un área más representativa o usar las pipetas. |
| **Brillo automático** | Ajusta el control **Brillo** de Exposición según la distribución tonal del positivo después de los niveles. Funciona en color y B/N y deja el valor disponible para edición manual. En un área sin tonos aprovechables conserva el brillo anterior. |
| **Corrección del positivo** | Decide si la próxima inversión empieza con la corrección activa. Parte de **Reducir dominantes** a 50 y **Comprimir colores intensos** a 15 cuando está marcada. **Naturalizar pieles** empieza desactivada. El control del módulo permite cambiar el efecto en la foto abierta. |
| **Aspecto de escáner** | Aplica el aspecto elegido en el primer positivado con Auto en color. **Frontier** parte de 25 %. Una vez aplicado puedes editar su intensidad en **Color y acabado**. |
| **Detalle y limpieza** | Activa **Microcontraste**, **Reducción de ruido impulsivo** o **Reducción de ruido** con sus valores actuales. Los filtros actúan sobre la imagen según sus propios controles. |

La protección sólo cubre los píxeles medidos. El recorte ya presente en el sensor sigue visible y los ajustes posteriores de exposición, curvas, aspecto o perfil de salida pueden volver a recortar. Los perfiles antiguos con la protección conjunta recuperan ambos extremos protegidos.

La herramienta original **Color → Negativo de película** también incorpora exclusión por lado, área manual y **Niveles del positivo**. El área sirve para calcular la referencia de entrada y sus autoniveles ajustan la luminosidad conjunta. Esta herramienta conserva su propio flujo de calibración y balance de salida. [Negativo de película](filmnegative-border.md)

## Ajustar el positivo

### Niveles, pipetas y balance RAW

- **Editor gráfico de niveles.** El histograma muestra el positivo del área medida antes de los niveles. Selecciona **RGB** para mover los canales juntos o **R**, **G** o **B** para editar un canal. Los manejadores inferiores ajustan negros, medios y blancos de entrada. Arriba están los extremos de salida y un segundo control de medios que comparte la misma gamma. Puedes editar los campos numéricos con el teclado. Un doble clic en un punto de entrada recupera el valor de Auto y un doble clic en un extremo de salida recupera 0 o 1.
- **Salida y controles por canal.** Despliega el bloque para editar **Negros**, **Medios** o **Blancos**. El deslizador **Global** mueve en paralelo los tres canales desde sus valores actuales hasta que uno llega al límite. Los deslizadores por canal permiten correcciones individuales. Sus botones de restablecimiento recuperan los valores del último cálculo de Auto cuando están disponibles.
- **Pipetas de neutralización.** Elige **Negros**, **Medios** o **Blancos** y pulsa sobre una zona que deba verse gris. La herramienta toma una muestra de 9 × 9 píxeles y ajusta sólo ese grupo de valores RGB, buscando un gris próximo al brillo de la muestra. Si la zona está saturada o queda fuera del margen de ajuste, elige otra. El clic derecho cancela la pipeta. Se habilitan con una inversión en color.
- **Balance de blancos RAW.** Los botones **Amarillo/Azul**, **Verde/Magenta** y **Rojo/Cian** ajustan el RAW en el sentido que indican sobre el positivo. Cada paso equivale a 50 K en la primera pareja y 0,02 en las otras dos. También puedes escribir un número de pasos. Restablece una pareja o las tres. Cuando autoconviertes, la referencia es el balance calculado. En inversión manual se toma el balance vigente antes de invertir. Si usas la pipeta del balance RAW, su nueva muestra pasa a ser la referencia y los contadores vuelven a cero.

Referencias de los controles y perfiles. [Inversión y niveles RGB](negative-levels.md), [balance RAW](negative-raw-white-balance.md)

### Corrección del positivo y aspecto Frontier

- **Reducir dominantes** actúa sobre los tonos medios cercanos al neutro. **Comprimir colores intensos** reduce suavemente la saturación extrema. La corrección se aplica justo después de invertir en color y antes de medir los automatismos. Por eso cambiarla puede cambiar lo que Auto calcula.
- **Naturalizar pieles** usa el color del positivo para detectar tonos compatibles con la piel. Su intensidad llega a 150. Por encima de 100 incluye una gama más amplia y puede afectar a madera, ropa u otros objetos de color parecido. Se puede usar con los otros dos deslizadores a cero.
- **Conservar rango RAW** es experimental y opcional. Mantiene valores flotantes inferiores a cero o superiores al blanco durante la inversión y la corrección. Está desactivado por defecto. Si lo cambias, vuelve a aplicar **Autoniveles**. El efecto se aprecia cuando existen valores extendidos aprovechables. Las zonas saturadas en la captura y los recortes de etapas anteriores se conservan.
- **Aspecto de escáner → Frontier** ofrece una aproximación tonal y de dominantes de los neutros. Actívalo manualmente para comparar intensidades. **0 %** equivale a un efecto nulo. Se guarda por foto y sólo actúa en color.

Detalles del proceso y alcance de la simulación. [Corrección del positivo](raw-color-neutralization.md), [aproximación Frontier](frontier-approximation.md)

### Tono y Color de copia

| Herramienta | Uso |
| --- | --- |
| **Tono de copia** | Mueve el punto a la derecha para aumentar el contraste y hacia arriba para aumentar el brillo. **Saturación** tiene su propio deslizador. Los controles manuales sirven también para fotografías normales y comparten los valores de **Exposición**. La varita recalcula Brillo para negativos ya invertidos en color o B/N. |
| **Color de copia** | Elige **Negros**, **Medios** o **Blancos** y mueve el punto hacia amarillo (arriba a la izquierda), verde (arriba a la derecha), magenta (abajo a la izquierda) o azul (abajo a la derecha). Edita los niveles RGB del grupo elegido. La varita calcula el **Balance RGB automático** y selecciona **Medios**. |

En ambos gráficos, **Mayús** fija un eje durante el arrastre. Las flechas permiten ajustar por pasos. Doble clic o **Inicio** restablece el ajuste. En Tono se recuperan brillo y contraste neutros. En Color se recuperan los últimos valores de Auto para negros y blancos cuando existen, o se neutraliza el balance en medios. Color de copia está disponible con inversión en color.

[Tono de copia](print-tone.md), [Color de copia](print-color.md)

## Mejoras generales de RawTherapee

Este capítulo reúne las mejoras de esta edición que puedes usar al revelar RAW de cámara con tus perfiles habituales. Puedes retocar la foto, comparar el resultado con una referencia neutra, guardar varias versiones y exportar desde el editor o por lotes. [Versión base de RawTherapee 5.13](https://github.com/RawTherapee/RawTherapee/releases/tag/5.13)

### Revelar y retocar

#### Curvas y color

- **Curvas de puntos.** Abre **Exposición → Curvas de puntos** y selecciona la general RGB o un canal individual. Haz clic para añadir un punto y arrástralo para ajustar. **Entrada** y **Salida** permiten fijar sus coordenadas en una escala de 0 a 255. Doble clic devuelve el punto a la diagonal. Clic derecho o **Supr** elimina un punto interior. Puedes restablecer sólo el canal activo o las cuatro curvas y copiarlas con el pegado parcial de perfiles. Se aplican después de **Curva 2** de Exposición y antes de las curvas RGB nativas. También puedes abrir la herramienta desde **Positivado**. [Curvas de puntos](negative-levels.md#curvas-de-puntos)
- **Mezclador de color.** En **Color**, activa la herramienta, elige una familia (**Rojo**, **Naranja**, **Amarillo**, **Verde**, **Cian**, **Azul**, **Púrpura** o **Magenta**) y ajusta **Tono**, **Saturación** o **Luminosidad**. La luminosidad usa el valor HSV. Los cambios se funden con los colores vecinos. En **Curvas** se pueden editar las curvas originales, incluidas las personalizadas que el ajuste simplificado no puede representar. Usa esa vista en edición por lotes. [Mezclador](color-mixer.md)
- **Pipetas del mezclador.** Elige la pipeta del ajuste que quieras aplicar, pulsa sobre una zona con color y arrastra verticalmente. Hacia arriba aumenta el valor y hacia abajo lo reduce. Mantén **Mayús** para un ajuste fino. La gama se fija al pulsar y el ajuste actúa sobre esa gama en toda la foto. El programa reparte de forma proporcional una muestra entre dos familias y descarta las zonas grises o negras. Con el modelo actualizado, la selección de color y las curvas comparten una referencia sRGB para que el resultado sea coherente al trabajar con perfiles como ProPhoto o Adobe RGB. Los perfiles antiguos conservan su modelo al abrirse. Si editas de nuevo un ajuste representable con las ocho familias, el mezclador pasa al modelo actual y el efecto puede variar. [Pipetas del mezclador](color-mixer-pipettes.md)
- **Ruedas de color.** En **Color → Virado de color**, selecciona **Ruedas de color**. Hay una rueda para sombras, una para medios y otra para luces. El ángulo elige el tono y la distancia al centro regula la fuerza. Los dos manejadores laterales cambian fuerza y tono por separado. Puedes usar las flechas, los deslizadores RGB y el control de **Luminosidad** de cada rango. **Intensidad** escala las correcciones y **Preservar luminancia** se aplica al color, de modo que el ajuste manual de luminosidad sigue disponible. **Reiniciar deslizadores** restablece los tres rangos. En lotes se usan los deslizadores RGB. [Ruedas de color](color-grading-wheels.md)
- **Deslizadores de color.** Los degradados indican el sentido de los cambios en controles como balance de blancos, mezclador de canales, virado, saturación, cromaticidad Lab y aberración cromática. En pares complementarios, la propia barra muestra los dos colores y el punto neutro. El degradado sigue visible al cambiar de tema. [Inventario de deslizadores](color-slider-changes.md)

#### Pincel corrector e historial

1. Abre **Detalle → Eliminación de manchas** o pulsa **J** para activar el **Pincel corrector**. Con **Origen automático**, pinta sobre una mota, una marca o una imperfección. El programa busca textura en una zona cercana y la integra con el color y el borde del destino en un único trazo.
2. Para elegir la muestra, pulsa **Alt/Opción+clic** sobre el origen y pinta en el destino. Si ya hay una reparación, puedes arrastrar su tirador de origen para corregir la muestra o mover su marcador de destino. **Mayús+clic** selecciona una reparación y **Supr** o **Retroceso** la elimina.
3. Usa **Cmd+rueda** en macOS o **Ctrl+rueda** para cambiar el tamaño del siguiente trazo. Añade **Mayús** para ajustar el suavizado del borde. El contorno del pincel muestra el tamaño y el alcance del suavizado. **H** vuelve a la herramienta Mano.

Las reparaciones se guardan en el PP3 y se aplican en la vista previa y en la exportación. **Borrar todas las correcciones** retira las reparaciones de la foto y queda registrado en el historial. [Pincel corrector en el código](../rtgui/tools/spot.cc), [prueba del pincel](../tools/test_spot_brush_ui.cc)

Cada arrastre de un deslizador o una curva y cada trazo del pincel se registra como un paso al terminar. Dos arrastres consecutivos en el mismo control se pueden deshacer por separado. Usa **Cmd/Ctrl+Z** para deshacer y **Cmd/Ctrl+Mayús+Z** para rehacer. El gesto también se cierra al soltar fuera del control o si la ventana pierde el foco, conservando el último ajuste. [Historial](history-undo.md), [finalización de arrastres](pointer-interactions.md)

### Comparar y gestionar versiones

#### Comparador con divisor

Activa el icono con divisor junto al botón de **Antes/Después**. A la izquierda aparece un revelado neutro con el balance de cámara y a la derecha la edición actual. Esto también permite comparar contra el negativo sin invertir si lo estás positivando. Los dos lados comparten giro, recorte, zoom y encuadre. Arrastra la línea para ver más de un lado o haz doble clic para centrarla.

La referencia se prepara en segundo plano cuando el editor queda libre. Si activas el comparador antes, el programa solicita la referencia en ese momento y muestra **Preparando original…** mientras la calcula. Una vez lista se reutiliza al alternar y mientras cambias el color o el tono. Si cambias la geometría o el perfil de pantalla, puede recalcularse. El botón original permite volver al comparador de historial en dos paneles. Ambos modos son herramientas de visualización del editor. [Comparador](image-comparison.md)

#### Copias virtuales y miniaturas

1. En el menú contextual de la miniatura, elige **Crear copia virtual**. También puedes duplicar una copia. Las miniaturas llevan un icono de dos fotos y conservan sus propios ajustes, calificaciones y etiquetas.
2. Edita y exporta cada versión por separado. Por ejemplo, puedes probar un virado frío y otro cálido a partir del mismo RAW. El PP3 de cada copia se guarda junto al original con un número y un identificador único. Al mover o renombrar una foto desde el navegador del programa, sus perfiles de copia la acompañan. Si trasladas el RAW desde Finder o el explorador, lleva también esos PP3.
3. **Mostrar en Finder** o **Mostrar en carpeta** localiza el RAW. **Eliminar copia digital** retira sólo el perfil de la copia y su caché. **Mover la imagen a la papelera** usa la papelera interna de RawTherapee. La eliminación permanente del RAW está en las operaciones avanzadas y elimina sus copias asociadas.

La cola conserva una instantánea del revelado y puede exportar una copia ya eliminada si sigue disponible el RAW. Los nombres automáticos incluyen un sufijo de copia. Un marco identifica el documento activo, original o copia, aunque la selección del navegador sea otra. Usa **Alt+B** (**Opción+B** en macOS) para ocultar o mostrar la tira del editor. [Copias virtuales](virtual-copies.md)

#### Navegación y previsualización

- **Miniaturas fieles y persistentes.** Las fotos editadas utilizan una miniatura con su revelado y orientación. El programa la prepara en segundo plano y da prioridad a las entradas visibles. La guarda para reutilizarla al volver a la carpeta o reiniciar. Puedes conservar la preferencia **Mostrar miniatura JPEG embebida si el raw no se ha editado** para ver el JPEG de cámara en los RAW sin ajustes. [Miniaturas fieles](editor-performance.md#miniaturas-fieles-al-revelado)
- **Indicador de actualización.** La capa gris y la rueda indican que una miniatura visible aún espera la imagen de sus ajustes actuales. La foto abierta en el editor queda fuera del sombreado. Cambiar el tamaño de las miniaturas reutiliza la previsualización disponible. [Indicador de miniaturas](editor-performance.md#indicador-de-ajustes-pendientes-en-las-miniaturas)
- **Desplazamiento con zoom.** Al mover una imagen ampliada con la mano, se conserva el detalle ya dibujado en la parte que sigue visible. Las zonas nuevas se rellenan con la vista general hasta que se actualiza el detalle. El motor calcula las reparaciones del pincel en sus regiones de origen y destino antes de reducirlas, para mantener el retoque visible tanto en la vista detallada como en la reducida. [Desplazamiento en el código](../rtgui/panningpreview.h), [procesado del pincel](../rtengine/spot.cc)
- **Histogramas del editor.** El histograma de croma, luminosidad y RGB se calcula en una sola pasada. La interfaz agrupa las actualizaciones pendientes y muestra la última, incluso al cambiar rápido de foto. Esta optimización es automática y conserva los recuentos. [Histogramas y mediciones](editor-performance.md#cambios)

### Capturar con Hotfolder

1. Abre **Hotfolder** en la barra lateral, por encima del navegador. Selecciona la carpeta local donde el programa de captura deja los RAW.
2. Elige **Sin autoconversión (solo importar)** para capturas digitales normales. Si estás digitalizando negativos, elige **Autoconversión: Color** o **Autoconversión: Blanco y negro**. En esos modos puedes configurar borde, protecciones, acabado y detalle. **Usar ajustes actuales de positivado** copia la configuración de la foto abierta. Cada captura conserva la configuración vigente cuando se detecta y calcula sus propios niveles.
3. Pulsa **Iniciar** antes de hacer las capturas. De forma predeterminada el archivo debe pasar dos segundos sin cambios para que el programa intente leerlo. Se detectan RAW nuevos en esa carpeta. Con **Seguir la última captura** se abre la última foto procesada en el editor. Desmárcalo para revisar otra foto mientras sigue la importación.
4. Usa **Pausar** para seguir detectando capturas y dejar los trabajos en espera. **Continuar** reactiva el procesamiento. **Detener** guarda los pendientes para recuperarlos mediante **Reanudar capturas pendientes guardadas**. **Reintentar errores** repite los que fallaron. Si se desconecta o cambia la carpeta, la sesión se pausa hasta que recuperes la original o inicies una nueva sesión.

En **solo importar**, la foto entra en la galería con su perfil habitual o con sus ajustes guardados. El programa de la cámara sigue escribiendo las capturas y Hotfolder las detecta y abre si está activado el seguimiento. Puedes dejar la sesión en marcha mientras editas otra foto. El guardado de perfiles, la edición y la exportación se hacen desde sus controles habituales. [Importación sin autoconversión](hotfolder.md#captura-sin-autoconversión)

La autoconversión escribe un PP3 junto al RAW y actualiza la miniatura. Omite las imágenes con ajustes existentes y las que están abiertas o cambiaron durante la preparación. Hotfolder conserva los originales y prepara el revelado. Para obtener JPG o TIFF usa **Guardar como** o la **Cola**. La conversión de Hotfolder mide sobre su propia previsualización y puede dar un Auto ligeramente distinto al del editor. [Hotfolder](hotfolder.md)

### Exportar JPG y usar la cola

1. Abre **Guardar como** desde la barra del editor y elige **JPG**. En **Lado más largo (px)** escribe, por ejemplo, **2400** para que el lado mayor del archivo final mida 2400 píxeles. Con **0** se usa el tamaño resultante de los ajustes de edición.
2. Elige calidad y submuestreo. **Peso estimado** muestra un intervalo calculado con el codificador JPG. Se aprovecha la previsualización preparada y, si falta, se intenta generar una muestra reducida en segundo plano. Los cambios de calidad y tamaño reutilizan esa muestra. El grano, el enfoque, los perfiles y los metadatos pueden cambiar el peso final.
3. Guarda inmediatamente o envía el trabajo a la **Cola**. Para aplicar las opciones de esa entrada, activa **Forzar opciones de guardado** al encolarla. Para usar la configuración común de la cola, desmarca la casilla. El panel de formato de la cola estima el peso para la entrada seleccionada o para la primera si ninguna está seleccionada. Usa el interruptor de inicio para procesar las entradas.

El lado largo se aplica sobre la composición final con su proporción, recorte y marco. Se guarda como opción de JPG y los ajustes de revelado quedan disponibles para otras exportaciones. Si el tamaño solicitado es demasiado grande, el programa pide un valor menor. Si falla la escritura en la cola, revisa el destino y vuelve a iniciar el trabajo que quedó pendiente. TIFF y PNG usan sus propios controles de formato. [Validación de JPG](workflow-dec17-validation.md#exportación-y-precisión-del-peso), [prueba de guardado y cola](../tools/test_jpeg_export_ui.cc)

## Rendimiento, compatibilidad y pruebas

- **Conversión más fluida.** La última fase de Auto reutiliza el RAW y su demosaico cuando el cambio sólo afecta al positivo. Si cambian parámetros de sensor, óptica u otros datos que afectan a ese cálculo, el motor los vuelve a procesar. La referencia neutra del comparador usa un único trabajador de carga y libera sus recursos al ocultar o cerrar la vista. Los tiempos dependen del RAW, el método de demosaico y el estado de la caché. [Fluidez del editor](editor-performance.md), [validación del flujo clásico](classic-workflow-validation.md)
- **Procesamiento y memoria.** Las tablas de las curvas de puntos se reutilizan al ajustar otras herramientas y los canales con curvas iguales las comparten. Las tablas de niveles del positivado también se reutilizan mientras sean válidas. Hotfolder limita los resultados RAW decodificados en espera y reduce el trabajo en reposo. [Curvas y recursos](resource-efficiency.md#ampliación-del-27-de-noviembre-limpieza-y-previsualización), [rendimiento del editor](editor-performance.md)
- **Perfiles e historial.** Los ajustes nuevos se guardan en los PP3 cuando son parte del revelado. Las herramientas vinculadas comparten los valores ya existentes de Exposición y niveles. Los controles que ya existían conservan su compatibilidad con los perfiles anteriores; una versión anterior de RawTherapee puede ignorar funciones nuevas del PP3.
- **macOS.** El empaquetado incluye los cargadores y recursos GTK que necesita la aplicación, como iconos y traducciones. Los resuelve dentro del paquete trasladado y usa rutas temporales cuando el cargador las necesita. CMake detecta el OpenMP de Homebrew con Apple Clang y el informe de compilación indica si está disponible. [Empaquetado](workflow-dec17-validation.md#pruebas-ejecutadas), [dependencias](../cmake/Dependencies.cmake)

Las comprobaciones de esta edición se realizaron en **macOS ARM64** e incluyen interfaz, perfiles y exportaciones mediante el motor. Las cifras de las notas técnicas corresponden a sus bancos de pruebas y a la versión que se indica en cada documento.

Para repetir las comprobaciones, construye primero **rawtherapee** y **rawtherapee-cli** con CMake y Ninja. Las pruebas gráficas requieren una sesión de escritorio. Los scripts generan sus propios datos de prueba o aceptan RAW opcionales de sólo lectura.

```sh
python3 tools/run_classic_workflow_tests.py --help
python3 tools/run_hotfolder_tests.py --help
python3 tools/run_thumbnail_fidelity.py --help
python3 tools/run_preview_performance.py --help
```

[Compilación y licencia del proyecto](../README.md#compilation-branches-and-git)

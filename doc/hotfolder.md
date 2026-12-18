# Hotfolder de captura

Primera versión para probar capturas conectadas y ajustar el flujo de trabajo.
El programa de tethering sigue guardando los RAW; RawTherapee los detecta,
incorpora a la galería y muestra al terminar. Puede importar capturas normales
o positivar negativos automáticamente.

La pestaña distribuye los controles en cuatro bloques: **Captura**, **Positivado**,
**Sesión** y **Estado**. Aprovecha el ancho disponible con dos columnas y se
reorganiza en una sola cuando la ventana es estrecha, manteniendo el tema y las
preferencias de escala de la interfaz.
Los bloques y las acciones incluyen iconos del mismo estilo que el resto del
programa. El botón Pausar cambia al icono de reproducción al ofrecer Continuar.
La pestaña lateral usa una carpeta sólida con una cámara, acorde con el icono
del navegador de archivos.

## Primera prueba

1. Abre la pestaña **Hotfolder**, situada arriba del todo en la barra lateral,
   por encima de **Navegador de archivos**. Los accesos de la galería y del editor
   llevan a esa pestaña.
2. Elige la carpeta donde guarda los RAW el programa de captura.
3. Selecciona **Sin autoconversión (solo importar)** para capturas normales, o
   **Autoconversión: Color** / **Blanco y negro** para negativos. En autoconversión,
   activa las opciones automáticas, el porcentaje de borde y el aspecto de escáner.
   **Usar ajustes actuales de positivado** copia estas opciones desde la foto abierta,
   incluidos los valores de los filtros nativos seleccionados.
4. Pulsa **Iniciar** antes de guardar las capturas nuevas en esa carpeta.
5. Cada RAW nuevo se incorpora cuando su escritura parece estable y puede leerse.
   En autoconversión se guarda `nombre-del-raw.ext.pp3` con el positivado.
   Se actualiza la galería y se abre la imagen si está activado **Seguir la última
   captura**, tanto para importaciones como para conversiones.

Los archivos que ya estaban en la carpeta al iniciar se muestran, pero no se
autoconvierten. La autoconversión omite fotografías con perfiles existentes,
abiertas o modificadas durante su preparación. El RAW original no se modifica.

Puedes cambiar de pestaña y seguir capturando. Desactivar **Seguir la última
captura** permite revisar otra imagen mientras continúa el trabajo.
En modo de pestañas se conserva una sola vista de captura; las pestañas de otras
fotografías permanecen abiertas.

## Captura sin autoconversión

**Sin autoconversión (solo importar)** utiliza el perfil habitual de cada RAW y
respeta los ajustes que ya tuviera. Los controles de positivado se muestran
inactivos y se ignoran en las nuevas importaciones; conservan sus valores para
cuando vuelvas a un modo de autoconversión.

El Hotfolder no crea un PP3 de conversión ni aplica brillo, balance RGB, filtros o
aspecto de escáner automáticos en este modo. El editor mantiene su comportamiento
habitual de revelado y guardado de perfiles al editar o cambiar de fotografía.
La opción de modo queda guardada al cerrar el programa y también forma parte de
los ajustes de cada captura pendiente.

## Ajustes y controles de sesión

- **Pausar** deja de tomar trabajos nuevos de la cola, pero continúa detectando
  capturas. La conversión que ya estaba en curso puede terminar. **Continuar**
  reanuda el consumo de la cola.
- **Detener** cancela los resultados pendientes de publicación. Los RAW permanecen
  disponibles y los trabajos sin terminar se registran para reanudarlos.
- **Reanudar capturas pendientes guardadas** recupera esos trabajos de la última
  sesión, para la misma carpeta. No procesa automáticamente todos los archivos
  antiguos de la carpeta.
- **Reintentar errores** vuelve a intentar los trabajos que fallaron, por ejemplo
  después de terminar una transferencia interrumpida o recuperar permisos.
- **Mostrar carpeta en la galería** abre el navegador y muestra la carpeta vigilada. Cambiar de
  carpeta en el explorador no detiene la sesión.

Las opciones se guardan como configuración del Hotfolder. Cada captura conserva
las opciones que estaban seleccionadas cuando se detectó; los cambios posteriores
afectan a las capturas siguientes, incluidas las que lleguen durante una pausa.
Las preferencias recordadas de ajustes automáticos y borde inicializan una
configuración nueva; después la sesión tiene su propia configuración.

Copiar los ajustes de una foto no copia sus niveles ya calculados, brillo resuelto,
referencia de blancos RAW, selección manual ni borde editado localmente. Cada RAW
recibe su propio análisis. El aspecto de escáner automático utiliza el selector
de esta ventana y su intensidad predeterminada; actualmente Frontier al 25 %.
En blanco y negro se omiten el balance RGB y el aspecto de escáner; sus opciones
se conservan para futuras capturas en color.

## Transferencia, procesamiento y guardado

Se vigila una carpeta local sin subcarpetas. Se combinan los avisos del sistema
con una exploración periódica. Los JPEG acompañantes, PP3, XMP y extensiones
temporales no entran en la conversión. Un temporal renombrado a una extensión RAW
admitida se detecta como captura nueva.

Sin novedades, la comprobación periódica se hace cada 5 segundos y no actualiza
innecesariamente la interfaz. Los avisos del sistema solicitan una revisión
inmediata; los archivos que aún se están escribiendo se revisan cada 0,5 segundos.
Si los avisos no están disponibles, la detección en reposo puede tardar unos
5 segundos.

Si la carpeta desaparece, se mueve o deja de poder leerse, la sesión se pausa
y conserva los trabajos pendientes. Restablece la carpeta original y pulsa
**Continuar**. Si aparece una carpeta distinta en la misma ruta, no se acepta
automáticamente: para utilizarla, detén e inicia una sesión nueva. La distinción
usa la identidad proporcionada por el sistema de archivos, cuando está disponible.
La cola no contiene copias de los originales: no recupera RAW borrados.

La espera predeterminada es **2 segundos sin cambios de tamaño o modificación**,
ajustable en la ventana. Después se comprueba la lectura RAW y se verifica de nuevo
el archivo antes de publicar. Una pausa larga de escritura puede parecer estable;
la prueba con el software real de tethering permitirá ajustar este tiempo. Si ese
software publica mediante un temporal y un renombrado final, se aprovecha ese flujo.

Un único trabajador atiende las capturas de la cola. En autoconversión usa un procesador propio,
sin simular clics sobre los controles del editor. La preparación y los cálculos de
niveles, balance RGB, brillo, filtros y aspecto de escáner se comparten con el
positivado habitual. El análisis del Hotfolder utiliza una previsualización de
aproximadamente 1600 píxeles como máximo en su lado mayor. El tiempo depende del
RAW y de las herramientas; el ajuste Auto puede variar ligeramente respecto a
otro tamaño de previsualización del editor.

El PP3 se escribe primero en un archivo temporal y se publica sin reemplazar un
perfil que haya aparecido entretanto. También se actualizan los parámetros de
caché y la miniatura positiva. La apertura automática conserva los ajustes de la
sesión, sin imponer de nuevo el borde global recordado. El archivo RAW cargado se
reutiliza al abrir el editor, evitando una segunda decodificación.
En el modo de solo importar se valida y carga el RAW para abrirlo, sin las dos
pasadas de análisis y conversión ni la escritura de un perfil automático.

El trabajador espera la confirmación de publicación antes de convertir la
siguiente captura. Así, si la interfaz tarda en responder, no se acumulan RAW
decodificados pendientes. Las capturas con los mismos ajustes comparten su
configuración en memoria y sus perfiles pendientes no se reescriben en cada
actualización del registro.

La información de sesión está en el subdirectorio `hotfolder` del directorio de
configuración de RawTherapee. Incluye las preferencias y los trabajos pendientes;
los perfiles temporales de trabajos terminados se retiran de ese registro.
No se exportan JPEG/TIFF automáticamente.

## Validación realizada

- `tools/make_hotfolder_test_raw.py` genera un DNG Bayer sintético sin compresión.
- `tools/test_hotfolder.cc` prueba decodificación RAW, resultados y PP3, filtros,
  aspecto, importación sin cambios, perfiles existentes, orden de cola,
  configuración por captura, pausa y reanudación con modos mezclados.
- `tools/test_hotfolder_failures.cc` prueba escritura lenta, nombres Unicode,
  renombrado final, RAW inválido y reintentos, error de permisos, cancelación y
  conflictos con el RAW, el perfil en disco y los ajustes en caché.
- `tools/test_hotfolder_ui.cc` prueba la pestaña integrada, su orden y atajos,
  las disposiciones vertical/horizontal, galería, apertura automática de positivos
  y RAW normales, seguimiento independiente, perfiles existentes y borde de sesión.
- `tools/test_hotfolder_resources.cc` prueba reposo, perfiles inmutables, espera
  de publicación, carpeta borrada durante el procesamiento, sustitución y
  restauración de carpeta, identidad persistente y errores de escritura del registro.
- `python3 tools/run_hotfolder_tests.py` compila y ejecuta las seis variantes
  de pruebas con datos, perfiles y cachés temporales; requiere una compilación
  Ninja y una sesión gráfica.
- Se mantienen las pruebas existentes de brillo automático, balance RGB, filtros
  automáticos y aspecto de escáner.

Queda la evaluación con la cámara, los RAW y el software de tethering reales del
usuario. El diseño de referencia está en [hotfolder-design.md](hotfolder-design.md).
La revisión de CPU, memoria, disco y posibilidades de GPU está en
[resource-efficiency.md](resource-efficiency.md).

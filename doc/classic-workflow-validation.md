# Autoniveles protegidos y comparación con caché

La validación se hizo sobre una compilación recuperada del motor clásico de positivado. La inversión clásica, su
balance RAW, la corrección del positivo y el aspecto de escáner conservan su
procesamiento. La protección es opcional, viene desactivada y se guarda en PP3.

## Cambios

- Autoniveles protegidos: se conservan todos los intervalos ocupados del histograma
  del área elegida, con redondeo hacia fuera. Los controles de salida reciben un
  ajuste afín común RGB que reserva margen respecto a las alertas actuales
  (9/255–252/255 con los umbrales predeterminados 8/253).
- La misma tabla de niveles aplica una transición racional suave en el 2% de
  cada extremo del intervalo normalizado. El 96% central mantiene su función
  anterior antes de gamma. Así, un detalle de resolución completa ausente del
  histograma reducido no queda convertido en una meseta negra o blanca. No hay
  otro pase por los píxeles. La medición de brillo, balance RGB y las soluciones
  de las pipetas utilizan esta misma función y su inversa.
- La referencia neutral de comparación se carga con un único trabajador de
  fondo, después de la primera previsualización del editor visible. Su vista
  detallada sigue el zoom y el encuadre incluso con el divisor oculto. Activar,
  desactivar y mover el divisor sólo requiere dibujar los píxeles preparados.
- Se ignoran en la clave de caché los campos inactivos de perspectiva. Se
  demostró con IMG_0159 que el primer ajuste tonal rellenaba la focal EXIF
  0→60 mm y obligaba a reprocesar un «antes» cuya geometría no había cambiado.
  La focal sí invalida la caché cuando interviene en la perspectiva de cámara.
- Se corrigió una referencia caducada del histograma descubierta al repetir
  cambios de foto: el callback diferido capturaba por referencia los datos de
  un procesador ya destruido. Ahora conserva una copia propia y como máximo
  una actualización pendiente, sustituida por el último fotograma completo.
  No cambian los cálculos del histograma ni del motor de imagen.

## Comprobaciones

Compilación completa de GUI y CLI. Cinco exportaciones con la protección
inactiva coinciden píxel a píxel con las generadas por el ejecutable instalado
antes de los cambios: sin inversión, inversión, niveles RGB/gamma distintos,
blanco y negro y aspecto Frontier. Los originales de esas pruebas quedan en
`build/classic-workflow-validation/legacy`.

Las pruebas matemáticas comprueban monotonía y continuidad de pendiente de los
extremos, identidad de la zona central, la inversa de las pipetas y que el margen
no se acumula al repetir autoniveles. Las pruebas gráficas incluyen protección
activada/desactivada, reapertura PP3, conversión color/B&N, balance y brillo Auto,
área de medición, controles bidimensionales y algoritmos anteriores.

La prueba CLI conserva las regresiones anteriores y añade rampas neutras de
8/16 bits, persistencia, espacios de trabajo sRGB/ProPhoto y un rango de entrada
estrecho con detalle fuera de sus extremos. Este último conserva múltiples
valores distintos en ambas colas; no hay una meseta de recorte. La rampa exportada
protegida conserva su neutralidad y no alcanza 0/255 ni 0/65535.

La comparación se ha validado con un DNG sintético en modos de pestañas y editor
único, y con una copia temporal de IMG_0159. Se verifica la referencia preparada
antes de activar, el mismo raster neutral tras editar, reutilización al alternar,
zoom oculto, alineación exacta a ajuste de ventana y 200%, desplazamiento,
rotación/recorte, historial/perfil intactos y arrastre que termina al soltar o
perder el foco. También se ensayan archivo ausente y cierre durante una carga.

Las activaciones con caché preparada, incluido el dibujo software, estuvieron
aproximadamente entre 0,8 y 1,6 ms en el DNG y alrededor de 1,2 ms en IMG_0159.
Son mediciones locales con caché lista, no tiempos de carga del RAW ni garantías
sobre otros equipos o sobre la presentación física del monitor.

La regresión del histograma modifica y libera las muestras antes de ejecutar el
callback y comprueba el dibujo esperado. Cubre histograma normal/RAW, waveform,
parade y ambos vectorscopios; 64 entregas sin atender la interfaz conservan sólo
la última, y destruir el widget con una entrega pendiente termina correctamente.

## RAW reales

Se leen IMG_0133 e IMG_0159 sin modificar RAW ni PP3 originales. Para aislar los
niveles se utiliza el perfil neutro, WB de cámara, inversión activada, sin brillo
ni balance RGB automáticos, sin aspecto de escáner y un borde de medición del 6%.
No se han aplicado referencias de película ni calibraciones de densidad.

En cada foto, el área interior del histograma de previsualización contiene
388112 muestras por canal. El modo convencional coloca entre 720 y 770 muestras
por canal fuera de los límites de entrada (~0,19%). El modo protegido no descarta
ninguna muestra ocupada; sus extremos suaves también admiten valores adicionales
fuera del intervalo medido sin aplicar el recorte rígido anterior.

Los perfiles generados se exportaron asimismo mediante el CLI, con lado máximo
1000 px. Las imágenes, perfiles, histogramas y métricas se encuentran en
`build/classic-workflow-validation`. La imagen `real-exports-contact.jpg` compara
los resultados convencionales y protegidos con idénticos ajustes restantes.

## Límites

La protección actúa en los niveles de la inversión, en las coordenadas codificadas
que ya empleaba esa herramienta, antes de recuperar el RGB lineal y continuar el
revelado. No recupera muestras saturadas del sensor o recortadas en etapas
anteriores, ni inventa detalle en una región constante. Un extremo aislado puede
reducir el contraste del estiramiento conservador; el área elegida define su
medición. El filtrado de salida y otras herramientas conservan su comportamiento.

Las conversiones posteriores de espacio/gamut, otros ajustes y el remuestreo
pueden producir avisos o componentes RGB de salida en los límites. En las
exportaciones reales disminuyen mucho, pero no desaparecen todos; los porcentajes
exactos de componentes 0/255 están en `real-export-metrics.json`. Estos recuentos
no son una medición de clipping del sensor ni equivalen a píxeles enteramente
negros/blancos. No se ha añadido una desaturación o compresión de gamut implícita
para esconder esos avisos. La protección no debe describirse como una garantía
de cero recorte en toda exportación con cualquier combinación de herramientas.

La primera preparación del «antes», y una preparación tras cambiar realmente la
geometría o el perfil de monitor, siguen requiriendo trabajo. Una activación
inmediata antes de que termine conserva la indicación de carga. Las pestañas de
editor ocultas liberan la referencia para limitar memoria y la preparan al volver;
se conserva el editor principal y no se acumula un RAW adicional por pestaña.
La comparación histórica de dos paneles mantiene su referencia y funcionamiento.

## Reproducción

Con el proyecto configurado y compilado con Ninja:

```sh
python3 tools/run_classic_workflow_tests.py --work /tmp/rt-classic-workflow
```

`--raw` permite añadir rutas de RAW al diagnóstico de histogramas y generar
previsualizaciones/perfiles temporales. `--compile-only` compila sin abrir
ventanas; `--skip-gui` ejecuta la parte matemática y CLI. Las pruebas gráficas
utilizan ajustes, caché y DNG propios dentro de la carpeta de trabajo.

La aplicación de prueba se entrega en
`build/classic-workflow-package/RawTherapee.app`; la `.app` anterior del directorio
`build` permanece conservada. Los hashes, registros y UUID de la compilación
verificada se guardan en `build/classic-workflow-validation/verification.json`.

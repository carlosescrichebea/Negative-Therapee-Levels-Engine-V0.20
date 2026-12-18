# Pestaña de positivado y tono de copia

La pestaña **Positivado** (icono de película, atajo Alt-n) reúne:

- Negativo: inversión y niveles RGB.
- Tono de copia.
- Color de copia, vinculado a los controles de niveles RGB.
- Curvas de puntos RGB y por canal.

La herramienta nativa de película negativa permanece en Color. Exposición
conserva sus deslizadores originales. Tono de copia y las curvas de puntos
también pueden utilizarse en fotografías que no sean negativos.

Los botones de inversión manual, tanto en color como en B/N, dejan la curva 1
de Exposición lineal y desactivan la coincidencia automática con el histograma.
Conservan la curva 2, las curvas de puntos, los niveles RGB y los demás ajustes
del modo manual. La autoconversión sigue partiendo de ajustes de revelado base.
Abrir una foto o cargar un perfil no neutraliza sus curvas existentes.

## Control tonal

En el rectángulo, mover el punto a la derecha aumenta el contraste; moverlo
hacia arriba aumenta el brillo. El centro corresponde a brillo 0 y contraste 0.
Ambos ajustes recorren -100…100, con pasos de 1, como Exposición.

Un clic en el área coloca el punto; arrastrarlo ajusta ambos valores. El doble
clic, la tecla Inicio o el botón Restablecer brillo y contraste vuelven al
centro. Las flechas ajustan un paso y Mayús-flecha, diez pasos. El deslizador de
saturación es independiente, con el mismo rango y respuesta que Exposición;
conserva el comportamiento de restablecimiento de los deslizadores existentes.

## Una sola fuente de ajustes

La varita situada a la izquierda de Restablecer ejecuta **Brillo automático**.
Reutiliza `estimateNegativeBrightness` y los histogramas del área de autoniveles,
con los niveles RGB actuales. Actualiza el mismo brillo de Exposición y la
posición vertical del punto, conservando contraste y saturación. Es una acción
puntual: no cambia los checks de Ajustes automáticos ni ejecuta autoniveles.

Se habilita para negativos invertidos en color o B/N cuando está disponible el
histograma del área. En RAW sin inversión, los controles manuales siguen
disponibles. La espera del histograma actualiza únicamente el estado del botón,
sin recolocar ni interrumpir un arrastre del gráfico.

`ToneCurve` sigue siendo el único propietario de brillo, contraste y saturación
y el único panel que escribe esos campos de `ProcParams::toneCurve`. `PrintTone`
es una vista vinculada: no añade parámetros de procesado ni otro bloque PP3.
Su método `write` no sobrescribe los ajustes, independientemente del orden de
escritura de los paneles.

Los cambios del control bidimensional se envían juntos a los deslizadores
originales y utilizan su etapa de procesado y actualización `AUTOEXP`. Una
señal de presentación sincroniza la vista al editar los deslizadores, aplicar
autobrillo de negativos, completar exposición automática nativa, restablecer
Exposición o cargar perfiles e historial. Editar el control tonal desactiva la
exposición automática y el ajuste por histograma como los controles manuales
originales. La saturación conserva su comportamiento original.

Durante el arrastre, `DelayedCall` limita las actualizaciones de previsualización
a intervalos de 16…40 ms. Los movimientos se previsualizan sin añadir filas al
historial; al soltar se registra un solo ajuste combinado. Al cargar otra foto
se cancelan las notificaciones pendientes de la vista. Los parámetros editados
por lotes siguen perteneciendo a Exposición.

## Comprobaciones

`python3 tools/run_hotfolder_tests.py --tests print-tone` comprueba la
sincronización bidireccional, los extremos y el centro, clic sin cambios, doble
clic, historial por arrastre, Deshacer/Rehacer, autobrillo de negativos,
exposición automática asíncrona, cambio de perfil, persistencia PP3, edición por
lotes, pestaña y Favoritos. Las pruebas existentes `point-curves`,
`auto-settings`, `history` y `ui` cubren las regresiones de las herramientas
relacionadas y la navegación del editor.

`python3 tools/run_hotfolder_tests.py --tests print-auto` comprueba ambas
varitas: algoritmos compartidos, una sola actualización/paso de historial,
sincronización, edición manual posterior, independencia del contraste y
saturación, área de muestreo, B/N y disponibilidad del histograma.

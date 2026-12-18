# Copias virtuales

Las copias digitales se identifican mediante un icono de dos fotografías
superpuestas sobre la miniatura, en el navegador y la tira del editor. Al
pasar sobre él se muestra **Copia digital**. El icono procede de la identidad
persistente de la copia; no necesita una marca adicional en el RAW.

La acción de eliminación está directamente en el menú contextual:

- **Original:** **Mover la imagen a la papelera**, con confirmación. Usa la
  papelera interna de RawTherapee y permite recuperar la foto. El RAW y las
  copias digitales se conservan en disco.
- **Copia digital:** **Eliminar copia digital**, con confirmación. Solo
  elimina el perfil de esa versión y su caché; el original y otras copias
  permanecen intactos.
- **Selección mixta:** una confirmación explica las dos operaciones. Los
  originales pasan a la papelera interna y se eliminan únicamente las copias
  seleccionadas.

Ambas acciones actualizan el navegador inmediatamente. La marca de papelera
y los perfiles de cada copia se guardan por separado y sobreviven al reinicio.
La eliminación permanente del RAW continúa disponible entre las operaciones
de archivo avanzadas, con su confirmación y advertencia de versiones asociadas.

En el navegador o la tira de miniaturas, el menú contextual **Crear copia
virtual** crea una versión a partir de los ajustes actuales. También puede
copiarse una copia. Cada versión se muestra como **Copia virtual 1**, **2**,
etc., y se abre, ajusta y exporta por separado. La función sirve para negativos
y fotografías normales.

El mismo menú incluye **Mostrar en Finder** en macOS (**Mostrar en carpeta**
en otros sistemas). Desde una copia virtual localiza la imagen original,
compartida por las versiones, sin abrir el perfil de ajustes.

Se comparte el archivo de imagen original: no se crean RAW adicionales,
enlaces ni imágenes intermedias. Cada copia conserva sus ajustes en un PP3
junto al original, con un número y un UUID en el nombre:
`Foto.CR2.rtvc-1-<uuid>.pp3`. El UUID evita confundir una copia eliminada con
otra nueva aunque se reutilice su número. Estos perfiles se guardan siempre,
independientemente de las preferencias de guardado de perfiles ordinarios.

Las miniaturas, los parámetros, la selección y las pestañas de edición usan
la identidad de la versión; la lectura de píxeles y metadatos usa la ruta de
la imagen original. Cada copia tiene su caché de previsualización, procesada
con los mismos mecanismos de prioridad y visibilidad que otras fotos. Las
calificaciones y etiquetas de las copias se conservan en su PP3 y no modifican
el XMP compartido del original.

La geometría inicial de las miniaturas incluye su rotación, también al crear
una copia vertical sin caché previa. Si cambia la orientación, el contenedor
se recalcula a partir de los parámetros y se recolocan las miniaturas sin
cambiar de pestaña. Solo se redimensiona la entrada afectada; no se vuelven a
solicitar las previsualizaciones de todas las fotos para ajustar la disposición.

La copia toma los últimos ajustes del editor, incluso si su previsualización
todavía está calculándose. No se duplica la lógica de revelado: todos los
controles y las herramientas de positivado siguen usando `ProcParams`.

**Eliminar copia virtual** elimina solo ese perfil. El RAW, las otras versiones
y las exportaciones existentes se conservan. Un editor que todavía tenga
abierta esa copia no puede recrearla al guardar o cerrar. Eliminar el original
también elimina sus copias, y la confirmación lo indica.

La cola guarda una instantánea independiente de los ajustes, la ruta física
del original y la identidad de la versión. Una copia eliminada sigue pudiendo
exportarse si ya estaba en la cola y el original sigue disponible. Los nombres
automáticos de exportación incorporan un sufijo estable de copia para evitar
sobrescribir otra versión. Guardar como propone el mismo sufijo y permite
elegir otro nombre.

Renombrar, mover o copiar el archivo original desde la aplicación incluye sus
perfiles de copia. Las transferencias no sobrescriben perfiles existentes y
revierten las transferencias completadas si otra falla. Las operaciones de
archivo físico no están disponibles sobre una copia virtual individual.

Para trasladar una foto desde Finder/Explorador deben conservarse también sus
perfiles y sus nombres. Si el original desaparece o se renombra fuera del
programa, sus copias dejan de mostrarse; los perfiles conservados permiten
recuperarlas al restaurar la ruta del original.

Comprobaciones: `python3 tools/run_hotfolder_tests.py --tests virtual-copies
virtual-copies-single` prueba las identidades y los ajustes independientes,
las preferencias de perfiles, el aislamiento de XMP, las transferencias y su
reversión, la recuperación de la cola, la galería y el editor reales, la copia
de ajustes recientes, el borrado con un editor abierto y la reapertura de
carpetas en los modos de una imagen y de pestañas. También comprueba copias
verticales con caché fría y cambios de orientación y del contenedor sin
cambiar de pestaña.

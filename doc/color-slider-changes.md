# Deslizadores de color modificados

Se han añadido o migrado al mecanismo común los degradados de **97 controles**.
Además, **15 controles que ya tenían degradado** heredan la corrección de compatibilidad
con los temas. Total: **112 controles**, contando por separado los canales y rangos tonales.
Las apariciones de un mismo control en distintos puntos de edición local no se cuentan de nuevo.

Los controles con dos círculos en los extremos utilizan ahora una barra con sus colores.
Los iconos únicos que identifican un canal se conservan donde hacen falta para reconocerlo.
El cian se representa como cian; los iconos partidos e invertidos de aberración cromática
se interpretan como cian–rojo o amarillo–azul.

El estilo se aplica al control, sin depender de que un tema importe un CSS adicional.
Se mantienen el manejador, el texto, el foco y los bordes del tema elegido. Los controles
desactivados conservan su apariencia desactivada. No cambian los valores ni el procesamiento.

Los siete controles con un espectro multicolor (saturación de Exposición,
cromaticidad Lab, intensidades de tonos pastel y saturados, y croma, saturación
y colorido de Apariencia del color) distribuyen el arcoíris a lo largo de la barra,
con bandas verticales y una transición desde gris. Así los colores no quedan
apilados dentro del grosor del deslizador.

## Verificación de temas

Se han probado el dibujo de los degradados, los cambios de tema en la misma sesión y
los valores numéricos en los nueve CSS de tema incluidos:

- RawTherapee
- RawTherapee - Legacy
- TooWaBlue
- TooWaBlue - Bright
- TooWaBlue - Dark
- TooWaGrey
- TooWaGrey - Average Surround
- TooWaGrey - Bright
- TooWaGrey - Dark

Las vistas de comprobación están en `build/color-slider-previews/`.

## Lista completa

La columna de identificador permite localizar con precisión controles con nombres repetidos.

| Módulo / archivo | Control | Identificador | Degradado, de izquierda a derecha | Cambio |
|---|---|---|---|---|
| Puntos y máscaras locales (`controlspotpanel`) | Balance ab-L (ΔE) | `balan_` | amarillo → claro | Círculos sustituidos por degradado |
| Puntos y máscaras locales (`controlspotpanel`) | Color vista previa ΔE - intensidad | `colorde_` | azul/amarillo → gris → gris/verde | Círculos sustituidos por degradado |
| Puntos y máscaras locales (`controlspotpanel`) | Color de fondo para las máscaras de luminancia y color | `lumask_` | amarillo → gris | Círculos sustituidos por degradado |
| Blanco y negro (`blackwhite`) | Gamma azul | `gammaBlue` | amarillo → gris → azul | Degradado añadido |
| Blanco y negro (`blackwhite`) | Gamma verde | `gammaGreen` | magenta → gris → verde | Degradado añadido |
| Blanco y negro (`blackwhite`) | Gamma roja | `gammaRed` | cian → gris → rojo | Degradado añadido |
| Blanco y negro (`blackwhite`) | Mezcla B/N: azul | `mixerBlue` | oscuro → azul → claro | Degradado añadido |
| Blanco y negro (`blackwhite`) | Mezcla B/N: cian | `mixerCyan` | oscuro → cian → claro | Degradado añadido |
| Blanco y negro (`blackwhite`) | Mezcla B/N: verde | `mixerGreen` | oscuro → verde → claro | Degradado añadido |
| Blanco y negro (`blackwhite`) | Mezcla B/N: magenta | `mixerMagenta` | oscuro → magenta → claro | Degradado añadido |
| Blanco y negro (`blackwhite`) | Mezcla B/N: naranja | `mixerOrange` | oscuro → naranja → claro | Degradado añadido |
| Blanco y negro (`blackwhite`) | Mezcla B/N: púrpura | `mixerPurple` | oscuro → púrpura → claro | Degradado añadido |
| Blanco y negro (`blackwhite`) | Mezcla B/N: rojo | `mixerRed` | oscuro → rojo → claro | Degradado añadido |
| Blanco y negro (`blackwhite`) | Mezcla B/N: amarillo | `mixerYellow` | oscuro → amarillo → claro | Degradado añadido |
| Aberración cromática (`cacorrection`) | Azul | `blue` | amarillo → azul | Círculos sustituidos por degradado |
| Aberración cromática (`cacorrection`) | Rojo | `red` | cian → rojo | Círculos sustituidos por degradado |
| Mezclador de canales (`chmixer`) | Salida azul: contribución rojo | `blue[0]` | amarillo → gris → azul | Degradado añadido |
| Mezclador de canales (`chmixer`) | Salida azul: contribución verde | `blue[1]` | amarillo → gris → azul | Degradado añadido |
| Mezclador de canales (`chmixer`) | Salida azul: contribución azul | `blue[2]` | amarillo → gris → azul | Degradado añadido |
| Mezclador de canales (`chmixer`) | Salida verde: contribución rojo | `green[0]` | magenta → gris → verde | Degradado añadido |
| Mezclador de canales (`chmixer`) | Salida verde: contribución verde | `green[1]` | magenta → gris → verde | Degradado añadido |
| Mezclador de canales (`chmixer`) | Salida verde: contribución azul | `green[2]` | magenta → gris → verde | Degradado añadido |
| Mezclador de canales (`chmixer`) | Salida rojo: contribución rojo | `red[0]` | cian → gris → rojo | Degradado añadido |
| Mezclador de canales (`chmixer`) | Salida rojo: contribución verde | `red[1]` | cian → gris → rojo | Degradado añadido |
| Mezclador de canales (`chmixer`) | Salida rojo: contribución azul | `red[2]` | cian → gris → rojo | Degradado añadido |
| Apariencia del color (`colorappearance`) | Croma | `chroma` | gris → espectro multicolor | Degradado añadido |
| Apariencia del color (`colorappearance`) | Tono: azul | `colorhblue` | tonos vecinos alrededor de azul | Degradado añadido |
| Apariencia del color (`colorappearance`) | Tono: verde | `colorhgreen` | tonos vecinos alrededor de verde | Degradado añadido |
| Apariencia del color (`colorappearance`) | Tono: rojo | `colorhred` | tonos vecinos alrededor de rojo | Degradado añadido |
| Apariencia del color (`colorappearance`) | Matiz de salida | `greenout` | verde → magenta | Círculos sustituidos por degradado |
| Apariencia del color (`colorappearance`) | Matiz de la escena | `greensc` | magenta → verde | Círculos sustituidos por degradado |
| Apariencia del color (`colorappearance`) | Luminosidad J | `jlight` | oscuro → claro | Degradado añadido |
| Apariencia del color (`colorappearance`) | Colorido | `mchroma` | gris → espectro multicolor | Degradado añadido |
| Apariencia del color (`colorappearance`) | Brillo Q | `qbright` | oscuro → claro | Degradado añadido |
| Apariencia del color (`colorappearance`) | Saturación | `schroma` | gris → espectro multicolor | Degradado añadido |
| Apariencia del color (`colorappearance`) | Saturación: azul | `schromablue` | gris → azul | Degradado añadido |
| Apariencia del color (`colorappearance`) | Saturación: verde | `schromagreen` | gris → verde | Degradado añadido |
| Apariencia del color (`colorappearance`) | Saturación: rojo | `schromared` | gris → rojo | Degradado añadido |
| Apariencia del color (`colorappearance`) | Temperatura de salida | `tempout` | amarillo → azul | Círculos sustituidos por degradado |
| Apariencia del color (`colorappearance`) | Temperatura de la escena | `tempsc` | azul → amarillo | Círculos sustituidos por degradado |
| Virado de color (`colortoning`) | Luces: azul | `bluehigh` | amarillo → gris → azul | Degradado existente: compatibilidad de temas corregida |
| Virado de color (`colortoning`) | Sombras: azul | `bluelow` | amarillo → gris → azul | Degradado existente: compatibilidad de temas corregida |
| Virado de color (`colortoning`) | Tonos medios: azul | `bluemed` | amarillo → gris → azul | Degradado existente: compatibilidad de temas corregida |
| Virado de color (`colortoning`) | Sombras: luminosidad | `gradingLuminance[0]` | oscuro → gris → claro | Degradado existente: compatibilidad de temas corregida |
| Virado de color (`colortoning`) | Tonos medios: luminosidad | `gradingLuminance[1]` | oscuro → gris → claro | Degradado existente: compatibilidad de temas corregida |
| Virado de color (`colortoning`) | Luces: luminosidad | `gradingLuminance[2]` | oscuro → gris → claro | Degradado existente: compatibilidad de temas corregida |
| Virado de color (`colortoning`) | Luces: verde | `greenhigh` | magenta → gris → verde | Degradado existente: compatibilidad de temas corregida |
| Virado de color (`colortoning`) | Sombras: verde | `greenlow` | magenta → gris → verde | Degradado existente: compatibilidad de temas corregida |
| Virado de color (`colortoning`) | Tonos medios: verde | `greenmed` | magenta → gris → verde | Degradado existente: compatibilidad de temas corregida |
| Virado de color (`colortoning`) | Luces: rojo | `redhigh` | cian → gris → rojo | Degradado existente: compatibilidad de temas corregida |
| Virado de color (`colortoning`) | Sombras: rojo | `redlow` | cian → gris → rojo | Degradado existente: compatibilidad de temas corregida |
| Virado de color (`colortoning`) | Tonos medios: rojo | `redmed` | cian → gris → rojo | Degradado existente: compatibilidad de temas corregida |
| Mapeo de tonos (`fattaltonemap`) | Anclaje | `anchor` | oscuro → claro | Círculos sustituidos por degradado |
| Negativo clásico (`filmnegative`) | Frío/Cálido | `blueBalance` | azul → amarillo | Círculos sustituidos por degradado |
| Negativo clásico (`filmnegative`) | Magenta/Verde | `greenBalance` | magenta → verde | Círculos sustituidos por degradado |
| Negativo clásico (`filmnegative`) | Nivel de salida del negativo | `outputLevel` | oscuro → claro | Degradado añadido |
| Mezclador de color (`hsvequalizer`) | Tono del color seleccionado | `mixerAdjusters[0]` | adaptado al color seleccionado | Degradado existente: compatibilidad de temas corregida |
| Mezclador de color (`hsvequalizer`) | Saturación del color seleccionado | `mixerAdjusters[1]` | adaptado al color seleccionado | Degradado existente: compatibilidad de temas corregida |
| Mezclador de color (`hsvequalizer`) | Luminosidad del color seleccionado | `mixerAdjusters[2]` | adaptado al color seleccionado | Degradado existente: compatibilidad de temas corregida |
| Ajustes Lab (`labcurve`) | Brillo Lab | `brightness` | oscuro → claro | Degradado añadido |
| Ajustes Lab (`labcurve`) | Cromaticidad Lab | `chromaticity` | gris → espectro multicolor | Degradado añadido |
| Ajustes locales (`locallabtools`) | Ecualizador Azul-Amarillo/Rojo-Verde | `adjblur` | azul/amarillo → gris → rojo/verde | Círculos sustituidos por degradado |
| Ajustes locales (`locallabtools`) | Anclaje | `fatanchor` | oscuro → claro | Círculos sustituidos por degradado |
| Ajustes locales (`locallabtools`) | Anclaje | `fatanchorSH` | oscuro → claro | Círculos sustituidos por degradado |
| Ajustes locales (`locallabtools`) | Luminancia | `merlucol` | oscuro → claro | Círculos sustituidos por degradado |
| Ajustes locales (`locallabtools`) | Ecualizador blanco-negro | `noiselequal` | claro → oscuro | Círculos sustituidos por degradado |
| Ajustes locales (`locallabtools`) | Cálido/Frío y Artefactos  de color | `warm` | azul → naranja | Círculos sustituidos por degradado |
| Ajustes locales: ondas, log y apariencia (`locallabtools2`) | Adaptación cromática - Cat16 | `catad` | azul → naranja | Círculos sustituidos por degradado |
| Ajustes locales: ondas, log y apariencia (`locallabtools2`) | Adaptación cromática - Cat16 | `catadcie` | azul → naranja | Círculos sustituidos por degradado |
| Ajustes locales: ondas, log y apariencia (`locallabtools2`) | Desplazamiento | `offset` | oscuro → claro | Círculos sustituidos por degradado |
| Ajustes locales: ondas, log y apariencia (`locallabtools2`) | Umbral (punto gris) | `sigmoidthcie` | oscuro → claro | Círculos sustituidos por degradado |
| Ajustes locales: ondas, log y apariencia (`locallabtools2`) | Umbral (Punto gris) | `sigmoidthcie12` | oscuro → claro | Círculos sustituidos por degradado |
| Ajustes locales: ondas, log y apariencia (`locallabtools2`) | Umbral (punto gris) | `sigmoidthjzcie` | oscuro → claro | Círculos sustituidos por degradado |
| Ajustes locales: ondas, log y apariencia (`locallabtools2`) | Umbral (Punto gris) | `sigmoidthjzcie12` | oscuro → claro | Círculos sustituidos por degradado |
| Ajustes locales: ondas, log y apariencia (`locallabtools2`) | Asimetría de la sigmoide | `skewsig` | oscuro → claro | Círculos sustituidos por degradado |
| Invertir negativos / niveles (`negativelevels`) | Negros: rojo | `black[0]` | rojo → gris → cian; gris en modo B/N | Migrado del CSS del tema al control común |
| Invertir negativos / niveles (`negativelevels`) | Negros: verde | `black[1]` | verde → gris → magenta; gris en modo B/N | Migrado del CSS del tema al control común |
| Invertir negativos / niveles (`negativelevels`) | Negros: azul | `black[2]` | azul → gris → amarillo; gris en modo B/N | Migrado del CSS del tema al control común |
| Invertir negativos / niveles (`negativelevels`) | Tonos medios: rojo | `gamma[0]` | cian → gris → rojo; gris en modo B/N | Migrado del CSS del tema al control común |
| Invertir negativos / niveles (`negativelevels`) | Tonos medios: verde | `gamma[1]` | magenta → gris → verde; gris en modo B/N | Migrado del CSS del tema al control común |
| Invertir negativos / niveles (`negativelevels`) | Tonos medios: azul | `gamma[2]` | amarillo → gris → azul; gris en modo B/N | Migrado del CSS del tema al control común |
| Invertir negativos / niveles (`negativelevels`) | Negros globales | `global[0]` | claro → oscuro | Migrado del CSS del tema al control común |
| Invertir negativos / niveles (`negativelevels`) | Tonos medios globales | `global[1]` | oscuro → claro | Migrado del CSS del tema al control común |
| Invertir negativos / niveles (`negativelevels`) | Blancos globales | `global[2]` | claro → oscuro | Migrado del CSS del tema al control común |
| Invertir negativos / niveles (`negativelevels`) | Blancos: rojo | `white[0]` | rojo → gris → cian; gris en modo B/N | Migrado del CSS del tema al control común |
| Invertir negativos / niveles (`negativelevels`) | Blancos: verde | `white[1]` | verde → gris → magenta; gris en modo B/N | Migrado del CSS del tema al control común |
| Invertir negativos / niveles (`negativelevels`) | Blancos: azul | `white[2]` | azul → gris → amarillo; gris en modo B/N | Migrado del CSS del tema al control común |
| Aberración cromática RAW (`rawcacorrection`) | Azul | `caBlue` | amarillo → azul | Círculos sustituidos por degradado |
| Aberración cromática RAW (`rawcacorrection`) | Rojo | `caRed` | cian → rojo | Círculos sustituidos por degradado |
| Sombras y luces (`shadowshighlights`) | Luces | `highlights` | claro → oscuro | Degradado añadido |
| Sombras y luces (`shadowshighlights`) | Sombras | `shadows` | oscuro → claro | Degradado añadido |
| Exposición (`tonecurve`) | Punto negro | `black` | claro → oscuro | Degradado añadido |
| Exposición (`tonecurve`) | Brillo | `brightness` | oscuro → claro | Degradado añadido |
| Exposición (`tonecurve`) | Compensación de exposición | `expcomp` | oscuro → claro | Degradado añadido |
| Exposición (`tonecurve`) | Compresión de luces | `hlcompr` | claro → oscuro | Degradado añadido |
| Exposición (`tonecurve`) | Saturación | `saturation` | gris → espectro multicolor | Degradado añadido |
| Exposición (`tonecurve`) | Compresión de sombras | `shcompr` | oscuro → claro | Degradado añadido |
| Intensidad (`vibrance`) | Intensidad de tonos pastel | `pastels` | gris → espectro multicolor | Degradado añadido |
| Intensidad (`vibrance`) | Intensidad de tonos saturados | `saturated` | gris → espectro multicolor | Degradado añadido |
| Ondículas (`wavelet`) | Ecualizador reducc. ruido Azul-amarillo/Rojo-verde | `balchrom` | azul/amarillo → gris → rojo/verde | Círculos sustituidos por degradado |
| Ondículas (`wavelet`) | Ecualizador reducc. ruido Blanco-Negro | `ballum` | claro → oscuro | Círculos sustituidos por degradado |
| Ondículas (`wavelet`) | Azul–amarillo: luces | `bluehigh` | azul → amarillo | Círculos sustituidos por degradado |
| Ondículas (`wavelet`) | Azul–amarillo: sombras | `bluelow` | azul → amarillo | Círculos sustituidos por degradado |
| Ondículas (`wavelet`) | Azul–amarillo: tonos medios | `bluemed` | azul → amarillo | Círculos sustituidos por degradado |
| Ondículas (`wavelet`) | Verde–magenta: luces | `greenhigh` | verde → magenta | Círculos sustituidos por degradado |
| Ondículas (`wavelet`) | Verde–magenta: sombras | `greenlow` | verde → magenta | Círculos sustituidos por degradado |
| Ondículas (`wavelet`) | Verde–magenta: tonos medios | `greenmed` | verde → magenta | Círculos sustituidos por degradado |
| Ondículas (`wavelet`) | Desplazamiento | `offset` | oscuro → claro | Círculos sustituidos por degradado |
| Balance de blancos (`whitebalance`) | Ecualizador Azul/Rojo | `equal` | azul → rojo | Círculos sustituidos por degradado |
| Balance de blancos (`whitebalance`) | Tinte | `green` | magenta → verde | Círculos sustituidos por degradado |
| Balance de blancos (`whitebalance`) | Temperatura | `temp` | azul → amarillo | Círculos sustituidos por degradado |
| Balance de blancos (`whitebalance`) | Sesgo de temperatura en AWB | `tempBias` | azul → amarillo | Círculos sustituidos por degradado |

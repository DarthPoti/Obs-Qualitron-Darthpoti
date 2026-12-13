<p align="center">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="assets/qualitron-portada-fondo-oscuro-1280x640.png">
    <img src="assets/qualitron-portada-fondo-claro-1280x640.png" alt="Qualitron by DarthPoti" width="640">
  </picture>
</p>

# Qualitron by DarthPoti

**Plugin de OBS Studio que, al empezar tu directo de Twitch, comprueba en segundos si tus espectadores pueden elegir calidad y te lo dice con un semáforo.** Desde el mismo panel cambias el título y la categoría de tu directo en **Twitch, Kick y YouTube**.

¿Te ha pasado que inicias directo y solo se puede ver en «Original»? Twitch no siempre da **calidades** (1080p, 720p, 480p...) a los canales que no son Partner, y los espectadores con conexión justa se van. Normalmente toca ir al canal a mirarlo y, si no hay, parar y volver a empezar el directo hasta que salgan. Qualitron lo hace por ti.

Autor: **DarthPoti** · Versión: **2.0.0** · Licencia: GPL-3.0-or-later · **Windows 10/11, macOS 11+ (Apple Silicon e Intel) y Linux x86_64** · OBS Studio 30 o superior

## Características

- **Semáforo de calidades** en un panel de OBS: verde si hay calidades, rojo si solo está la original, ámbar mientras comprueba.
- **Rápido:** empieza a mirar a los 2 segundos de iniciar la transmisión y repite cada segundo hasta que Twitch publica tu directo. En cuanto Twitch publica tu directo, te lo dice en segundos.
- **Reinicio del directo** con un botón o **automático** (al segundo de ver que no hay calidades, con el número máximo de intentos que elijas y un botón para cancelarlo). Si se agotan los intentos sin calidades, para el directo y te avisa.
- **Información del directo** como en Twitch: título, categoría (con búsqueda mientras escribes), etiquetas, idioma, contenido de marca y clasificación del contenido. Muestra también si estás en directo, tus espectadores y el tiempo en directo.
- **Conexión con Twitch con un código** (como en una tele), sin contraseñas en OBS. Solo pide permiso para cambiar la información del directo.
- **Kick** (pestaña propia): título, categoría y etiquetas. Inicias sesión en la página oficial de Kick en tu navegador.
- **YouTube (beta)** (pestaña propia): título, categoría, miniatura y «Hecho para niños» del directo en curso o del próximo programado. Te conectas con un código en google.com/device. Mientras sea beta, solo pueden conectarse las cuentas de prueba que añada DarthPoti y la conexión dura 7 días (lo exige Google hasta verificar la app). Para tener acceso, escribe a darthpoti@codepoti.com con el email de la cuenta de Google de tu canal.
- **Borrar directos guardados muy cortos (opcional, desactivado de serie)**: si un directo dura menos de los minutos que elijas, Qualitron borra de Twitch su vídeo guardado. Solo ese vídeo y nunca el de un directo en marcha. Pide el permiso `channel:manage:videos` solo si activas la opción.
- Funciona **sin conectar la cuenta** si solo quieres el semáforo: escribe tu canal en «Ajustes del semáforo».
- **Guía dentro de OBS** con imágenes y botones Atrás/Siguiente la primera vez y con las **novedades** tras cada actualización (Herramientas › CodePoti › Qualitron).
- **Actualizaciones desde OBS:** avisa si hay versión nueva. En Windows la descarga, comprueba su huella SHA-256 y la instala; en Mac y Linux abre la página de descarga.
- En español e inglés.

## Cómo comprueba las calidades

Twitch no ofrece ninguna forma oficial de consultar las calidades de un directo. Qualitron abre, en una fuente de navegador privada de OBS que **no sale en tu directo ni suena**, el [reproductor oficial de Twitch para webs](https://dev.twitch.tv/docs/embed/video-and-clips/), silenciado y sin reproducir, y le pregunta qué calidades ofrece (`getQualities`), igual que lo vería un espectador. El reproductor se deja preparado desde que abres OBS (arrancarlo es lo que más tarda, sobre todo en algunos Mac), así que al empezar el directo la comprobación tarda menos de un segundo en cuanto Twitch publica tu directo. Como no reproduce el vídeo, apenas gasta conexión.

La página del reproductor la sirve el propio plugin solo para tu equipo (`http://localhost`, nunca hacia la red).

**Varias cuentas (desde la 2.1):** si emites a más de un canal de la misma plataforma, en cada pestaña del panel usa el selector **Cuenta › + Añadir otra cuenta** (hasta 4 por plataforma). Cada cuenta tiene su propio título, categoría y etiquetas. Para conectar una segunda cuenta, cierra antes la sesión de la primera en el navegador (o usa una ventana privada).

**Consejo:** con **Enhanced Broadcasting** (Retransmisión mejorada, en OBS › Ajustes › Emisión) tu equipo envía las calidades y Twitch las muestra siempre, si tu tarjeta gráfica lo admite (NVIDIA GTX 900 / AMD RX 6000 o superior). Desde la 2.1, si la tienes desactivada, el panel de Qualitron te propone activarla con un clic (se aplica al reiniciar OBS).

## Instalación

Descarga la última versión en [Releases](../../releases) y sigue la [guía de instalación](GUIA-INSTALACION.md).

- **Windows:** `Qualitron-X.Y.Z-windows-x64-instalador.exe` (o el .zip para copiarlo a mano).
- **macOS:** `Qualitron-X.Y.Z-macos.zip`, doble clic en `instalar.command`.
- **Linux:** `Qualitron-X.Y.Z-linux-x86_64.tar.gz`, ejecuta `instalar.sh`.

Necesita la fuente **Navegador** de OBS (viene con OBS de obsproject.com en los tres sistemas).

## Uso rápido

1. Abre OBS: verás el panel **Qualitron** (si no, menú **Paneles › Qualitron**).
2. Pulsa **Conectar con Twitch**, escribe el código en la página que se abre y pulsa **Autorizar**.
3. Cambia título, categoría o etiquetas si quieres y pulsa **Guardar en Twitch**. Para Kick o YouTube, cambia de pestaña en «Información del directo» y conecta esa cuenta.
4. Inicia la transmisión y mira el semáforo. Si sale en rojo, pulsa **Reiniciar directo** o activa el reinicio automático en **Ajustes del semáforo**.

## Privacidad

- Las conexiones se guardan solo en tu equipo, en la carpeta de ajustes de OBS (`plugin_config/qualitron/cuenta.json`, `cuenta-kick.json` y `cuenta-youtube.json`). «Desconectar» las borra y retira el permiso en cada plataforma.
- Cada persona conecta **su propia cuenta**: Qualitron solo cambia el canal de quien ha iniciado sesión en ese OBS.
- Qualitron solo habla con Twitch, Kick y Google/YouTube (APIs oficiales) y con GitHub (para avisar de versiones nuevas). No envía datos a nadie más.
- Para volver de Kick, el plugin escucha un momento en `http://localhost:51735/kick`, solo en tu equipo y solo mientras te conectas.

## Compilar

Ver `scripts/` (Windows se compila con MinGW desde Linux y el panel con MSVC; macOS con clang; Linux con gcc, `libobs-dev`, `libcurl` y `qt6-base-dev`). Cada versión se compila sola en GitHub Actions. Las claves secretas de las apps de Kick y YouTube **no están en el código**: GitHub Actions las mete al compilar desde los Secrets del repositorio (`KICK_CLIENT_SECRET`, `YOUTUBE_CLIENT_SECRET`, ver `scripts/gen-secretos.sh`). Si compilas tú, usa tus propias apps o pon `kick_client_id`/`kick_client_secret` y `youtube_client_id`/`youtube_client_secret` en `plugin_config/qualitron/ajustes.json`. Pruebas: `tests/test_qualities.c` (lista de calidades y servidor local), `tests/prueba_plataformas.c` (conexión con Kick y YouTube) y `tests/e2e-navegador.js` (servidor + página + reproductor de Twitch real con Playwright).

## Uso de IA (transparencia)

Qualitron se ha desarrollado con ayuda sustancial de un asistente de programación con IA (Claude, de Anthropic). La IA generó, siguiendo mis indicaciones, gran parte del código en C y C++/Qt, la página del comprobador, los scripts de compilación, el instalador, las pruebas automáticas, las imágenes de la guía y el icono provisional. Yo (DarthPoti) he definido las funciones y el diseño, lo pruebo en OBS Studio 33 y me encargo de mantenerlo y de atender los fallos que se reporten.

*Qualitron was developed with substantial help from an AI coding assistant (Anthropic's Claude). Under my direction, AI generated most of the C and C++/Qt code, the checker page, build scripts, installer, automated tests, guide images and the provisional icon. I (DarthPoti) defined the features and design, test it in OBS Studio 33, and maintain it and handle bug reports.*

## Licencia

GPL-3.0-or-later. Copyright (C) 2026 DarthPoti.

Qualitron no está afiliado ni respaldado por Twitch. Twitch es una marca de Twitch Interactive, Inc.

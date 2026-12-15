# Historial de cambios de Qualitron by DarthPoti

## 2.1.2 - 2026-12-15

- **Reinicio más rápido cuando no hay calidades.** Antes de dar el rojo, Qualitron vuelve a mirar a los 3 segundos (antes esperaba 15). En total, el directo sin calidades se reinicia unos 12 segundos antes.

## 2.1.1 - 2026-12-13

- El acceso a YouTube (beta) se pide ahora en **darthpoti@codepoti.com**, el correo de contacto de CodePoti.

## 2.1.0 - 2026-12-13

- **Nuevo: varias cuentas por plataforma.** Si emites a más de un canal de Twitch, Kick o YouTube a la vez, cada pestaña tiene un selector «Cuenta» con «+ Añadir otra cuenta» (hasta 4 por plataforma). Cada cuenta tiene su propio título, categoría y etiquetas (en YouTube también miniatura y «Hecho para niños»), así cada transmisión saliente lleva lo suyo. El semáforo de calidades sigue mirando la cuenta principal de Twitch.
- **Nuevo: botón para activar la Retransmisión mejorada de Twitch (Enhanced Broadcasting).** Si emites en Twitch con OBS 30.2 o posterior y la tienes desactivada, el panel te lo propone y la activa con un clic (se aplica al reiniciar OBS). Con ella tu equipo crea las calidades y las hay desde el primer segundo, sin reiniciar el directo. Necesita gráfica NVIDIA GTX 900 o superior o AMD RX 6000 o superior; Twitch lo comprueba al empezar y, si tu equipo no vale, OBS ofrece emitir sin ella. El reinicio automático queda como plan B. Si no la quieres, pulsa «No mostrar más».

## 2.0.0 - 2026-12-08

Versión estable.

- **Nuevo: Kick y YouTube.** El panel «Información del directo» tiene pestañas Twitch, Kick y YouTube. En Kick cambias el título, la categoría y las etiquetas (inicio de sesión en la página oficial de Kick). En YouTube (beta) cambias el título, la categoría, la miniatura y «Hecho para niños» del directo en curso o del próximo programado (conexión con un código en google.com/device; mientras sea beta solo pueden entrar cuentas de prueba: pide acceso en darthpoti@codepoti.com).
- **Nuevo (opcional): borrar los directos guardados muy cortos.** En «Ajustes del semáforo» puedes activar que Qualitron borre de Twitch el vídeo guardado de un directo que haya durado menos de los minutos que elijas (5 de serie). Viene desactivado. Solo borra el vídeo de ese directo y nunca el de un directo en marcha. Twitch pide un permiso más: hay que volver a conectar la cuenta una vez.
- Menú más ordenado: todo lo de Qualitron está ahora en **Herramientas › CodePoti › Qualitron** (submenú común a los plugins de DarthPoti).
- Desconectar una cuenta ya no puede dejar OBS esperando si la conexión a internet va lenta.
- Reinicio automático del directo en 1 segundo (antes 8) en cuanto se confirma que no hay calidades. Se puede seguir cancelando con «Cancelar reinicio».
- Si se agotan los reinicios automáticos y sigue sin calidades, Qualitron para el directo (no lo deja abierto sin calidades) y avisa de que no se ha logrado iniciar con calidades y que lo pruebes de nuevo.
- Incluye todo lo de las 1.0.1 y 1.0.2: comprobación casi inmediata con el reproductor de Twitch preparado desde que abres OBS, arreglos en Mac, avisos claros si algo bloquea la comprobación y registro paso a paso.

## 1.0.2 - 2026-12-07

- Comprobación casi inmediata: el reproductor de Twitch se deja preparado en oculto (sin reproducir) desde que abres OBS, y al empezar el directo solo tiene que volver a mirar tu canal (menos de 1 segundo en pruebas).
- Arreglado en Mac: en algunos equipos el reproductor de Twitch tarda 10-25 segundos en arrancar dentro de OBS y Qualitron lo daba por fallido. Ahora le espera hasta 45 segundos sin volver a empezar, y el panel avisa de que está tardando.

## 1.0.1 - 2026-12-07

- Arreglado en Mac: el semáforo se quedaba en ámbar («Comprobando calidades…») porque el navegador de OBS no cargaba el reproductor de Twitch oculto. Ahora se dibuja por dentro, sin salir en el directo.
- Si el comprobador o el reproductor de Twitch no arrancan, el semáforo lo avisa a los pocos segundos y explica qué revisar, en vez de quedarse esperando.
- El registro de OBS cuenta cada paso de la comprobación, para encontrar fallos más rápido.
- Servidor interno más robusto (cierra bien las conexiones en macOS).
- Imágenes de la guía sin marcas de juegos.

## 1.0.0 - 2026-12-07

Primera versión.

- Semáforo de calidades de Twitch en un panel de OBS: comprueba solo al empezar el directo, con el reproductor oficial de Twitch, en menos de 3 segundos.
- Reinicio del directo a mano o automático (máximo de intentos elegible y 8 segundos para cancelar).
- Información del directo desde el mismo panel con tu cuenta de Twitch: título, categoría, etiquetas, idioma, contenido de marca y clasificación; espectadores y tiempo en directo.
- Guía con imágenes y botones Atrás/Siguiente al instalar y novedades tras cada actualización.
- Actualizador integrado.
- Windows 10/11, macOS 11+ y Linux x86_64. En español e inglés.

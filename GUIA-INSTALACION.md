# Guía de instalación de Qualitron by DarthPoti

Necesitas OBS Studio 30 o superior. Cierra OBS antes de instalar.

## Windows 10/11

1. Descarga `Qualitron-X.Y.Z-windows-x64-instalador.exe` desde Releases.
2. Ábrelo. Si Windows avisa de que el archivo no está firmado, pulsa «Más información» › «Ejecutar de todas formas».
3. El instalador encuentra la carpeta de OBS solo. Si OBS está abierto, te pedirá que lo cierres.
4. Abre OBS. Verás el panel de Qualitron (si no, menú Paneles › Qualitron).

**A mano (zip):** copia el contenido de `obs-plugins` y `data` del zip dentro de la carpeta de OBS (normalmente `C:\Program Files\obs-studio`).

**Desinstalar:** Configuración de Windows › Aplicaciones › «Qualitron by DarthPoti».

## macOS 11 o superior

1. Descarga `Qualitron-X.Y.Z-macos.zip` y descomprímelo (doble clic).
2. Doble clic en `instalar.command`.
3. Abre OBS.

Se instala en `~/Library/Application Support/obs-studio/plugins/qualitron.plugin`.

### Si macOS dice que no puede abrirlo o te ofrece «Trasladar a la papelera»

Es normal: Qualitron no está firmado con una cuenta de desarrollador de Apple (cuesta 99 $/año) y macOS bloquea por defecto todo lo descargado de internet que no lo esté. **No lo mandes a la papelera**: pulsa **Hecho** (o **Cancelar**) y elige una de estas dos opciones.

**Opción A (sin Terminal):**
1. Abre **Ajustes del Sistema › Privacidad y seguridad**.
2. Baja hasta el apartado **Seguridad**. Verás un aviso: *«Se ha bloqueado el uso de "instalar.command"…»*. Pulsa **Abrir igualmente** y confirma con tu contraseña o Touch ID.
3. Vuelve a hacer doble clic en `instalar.command` y, si pregunta, pulsa **Abrir**.

(En macOS 14 o anterior también vale: clic derecho sobre `instalar.command` › **Abrir** › **Abrir**.)

**Opción B (Terminal, un solo comando):**
1. Abre **Terminal** (Aplicaciones › Utilidades).
2. Escribe `xattr -dr com.apple.quarantine ` (con un espacio al final), arrastra la carpeta descomprimida `Qualitron-X.Y.Z-macos` a la ventana de Terminal y pulsa Intro.
3. Ya puedes hacer doble clic en `instalar.command`.

**Instalación a mano (si prefieres no usar el script):** en Finder, menú **Ir › Ir a la carpeta…**, pega `~/Library/Application Support/obs-studio/plugins` (crea la carpeta `plugins` si no existe) y copia dentro `qualitron.plugin`. Después ejecuta en Terminal `xattr -dr com.apple.quarantine ~/Library/Application\ Support/obs-studio/plugins/qualitron.plugin` para que OBS pueda cargarlo.

## Linux x86_64

```bash
tar xzf Qualitron-X.Y.Z-linux-x86_64.tar.gz
cd Qualitron-X.Y.Z-linux-x86_64
./instalar.sh
```

Se instala en `~/.config/obs-studio/plugins/qualitron`. Para OBS instalado con Flatpak, copia la carpeta `qualitron` a `~/.var/app/com.obsproject.Studio/config/obs-studio/plugins/`.

## Primer uso

La primera vez que abras OBS aparecerá el panel de Qualitron y una guía de 8 pasos. Puedes volver a verla en Herramientas › CodePoti › Qualitron: guía de uso.

1. Pulsa **Conectar con Twitch** y autoriza con el código (o escribe tu canal en «Ajustes del semáforo» si solo quieres el semáforo).
2. Inicia la transmisión: el semáforo se pone verde si hay calidades o rojo si solo está la original.
3. Si sale en rojo: **Reiniciar directo**, o activa el reinicio automático.

**Necesita la fuente Navegador de OBS.** Viene con OBS descargado de obsproject.com. Algunas versiones de OBS de los repositorios de Linux no la traen: usa el PPA oficial de OBS o Flatpak.

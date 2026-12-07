# Imágenes de la guía (by DarthPoti)

Las imágenes de `data/guia/es` y `data/guia/en` (1120×520, se muestran a 560×260) se generan así:

```
# 1) capturas reales del panel (tema oscuro), en español e inglés
g++ -fPIC -std=c++17 $(pkg-config --cflags Qt6Widgets) -o vista tests/vista_panel.cpp src/ui-qt.cpp $(pkg-config --libs Qt6Widgets)
QT_QPA_PLATFORM=offscreen QT_SCALE_FACTOR=2 ./vista data/locale/es-ES.ini capturas/es/panel-
QT_QPA_PLATFORM=offscreen QT_SCALE_FACTOR=2 ./vista data/locale/en-US.ini capturas/en/panel-
# 2) icono (tools/marca/marca.py) y composición
python3 tools/guia/gen.py <carpeta fuentes> capturas <qualitron-icono-1024.png> 1.0.0 data/guia
```

Fuentes: Oswald y Share Tech Mono (licencia OFL). Después conviene reducir los PNG a 256 colores.
En cada versión nueva, cambia las novedades en `gen.py` y regenera al menos `novedades.png`.

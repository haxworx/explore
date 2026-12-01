# Explore

A simple file manager for Enlightenment and other Linux desktops.

Explore is written in C and uses EFL, with Elementary for the interface and Edje for themes. Directory loading and file operations run in background jobs, and a separate Ethumb helper generates image thumbnails.

## Screenshots

All twelve themes show the same Home folder in icon view.

### Default

![Default theme in icon view](docs/screenshots/default.png)

### Midnight

![Midnight theme in icon view](docs/screenshots/midnight.png)

### Atelier

![Atelier theme in icon view](docs/screenshots/atelier.png)

### Metallo

![Metallo theme in icon view](docs/screenshots/metallo.png)

### Rephormed

![Rephormed theme in icon view](docs/screenshots/rephormed.png)

### Silver Surfer

![Silver Surfer theme in icon view](docs/screenshots/silver-surfer.png)

### Photon

![Photon theme in icon view](docs/screenshots/photon.png)

### Observatory

![Observatory theme in icon view](docs/screenshots/observatory.png)

### Crazy Lab

![Crazy Lab theme in icon view](docs/screenshots/crazy-lab.png)

### Valve

![Valve theme in icon view](docs/screenshots/valve.png)

### Matrix

![Matrix theme in icon view](docs/screenshots/matrix.png)

### Tape Deck

![Tape Deck theme in icon view](docs/screenshots/tape-deck.png)

## Build and install

You’ll need a C compiler, Meson 0.61 or newer, Ninja, pkg-config, and the EFL development packages for Elementary, Eio, Efreet and Efreet MIME, Ecore File, and Ethumb. The build also needs `edje_cc`. Gettext is optional and enables translated catalogs.

```sh
meson setup build
meson compile -C build
meson install -C build
```

For a user-local install, configure with `meson setup build --prefix="$HOME/.local"`. To run from the build tree, use `build/src/bin/explore`.

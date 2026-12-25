# PanoView — Professional 360° Panorama Viewer

PanoView is the dedicated 360° panorama viewer in the **PANO SOFTWARE** family,
alongside Panostitch. It opens equirectangular panoramas at their native
resolution and is built for inspecting stitched images for sharpness, alignment
and problem areas.

Current version: **1.1.1** — see [CHANGELOG.md](CHANGELOG.md).

![PanoView 1.1.1](Screenshots/panoview-1.1.1.png)

## Features

- **Full-resolution rendering.** Images are no longer capped at 4096 pixels.
  PanoView queries the GPU's maximum texture size and, when a panorama is larger,
  uploads it as a padded 2D texture array of tiles instead of resizing the source.
- **Professional texture quality.** Mipmaps, anisotropic filtering and
  seam-corrected texture derivatives keep the image sharp while zooming and
  across the 360° wrap. GPU memory limits are queried (NVIDIA/AMD when the
  driver reports them) and a texture budget is enforced; a failed allocation
  retries at a lower resolution instead of crashing.
- **Responsive loading.** Image decoding and scaling run on a worker thread.
  Tile preparation and GPU uploads are released in small steps so the interface
  stays responsive while a large panorama is opening.
- **Reliable navigation.** Drag to look around, scroll or press `+`/`−` to zoom,
  and double-click (or press `R`/`Home`) to return to the saved default view.
  Mouse sensitivity is configurable and inertial panning is an optional
  preference.
- **Automatic rotation.** Start or stop with `Space` or the play button in the
  header. Speed and "resume after manual navigation" are preferences.
- **Saved viewing positions.** `Ctrl+S` stores yaw, pitch and zoom in an atomic
  sidecar next to the image (`<image>.view.json`). Reopening the image restores
  the same composition.
- **Modern interface.** The charcoal/lime palette, typography, iconography and
  54px top bar follow Panostitch 1.0.100.26. The filmstrip has numbered,
  visibility-driven async thumbnails and horizontal scrolling. Interface chrome
  scales with the window. The app icon and the 54×26 topbar capture emblem use
  the current PANO SOFTWARE family artwork.
- **Filmstrip and fullscreen.** `F6` toggles the filmstrip. Fullscreen hides the
  top bar after a few seconds of idle mouse movement and restores it when the
  mouse moves. `Esc` leaves fullscreen. The fullscreen top bar carries its own
  minimize, maximize/restore and close controls; windowed mode uses the native
  title bar. Each thumbnail has a corner X that removes it from the current
  carousel and navigation without deleting the file.
- **Optional technical panel.** `Ctrl+I` shows or hides yaw, pitch, FOV, source
  and render resolution, texture layers, GPU limit, filtering, load time and the
  file path. The technical values are hidden by default.
- **Update button.** The header shows the version and has an Update button. It
  checks the latest published GitHub Release for a newer `.deb`, downloads it and
  offers to install it through `pkexec`/`apt`. See [Updates](#updates).
- **Drag and drop.** Drop one or many images to open them; the drop target is
  shown immediately.
- **PanoStitch ready.** PanoView accepts one or more panorama paths on the
  command line and opens the first immediately. The package also provides the
  compatibility entry point Panostitch 1.0.100.26 looks for as `panoviewer`.

## Supported formats

JPG/JPEG/JPE, PNG, TIF/TIFF, WebP and BMP.

## Requirements

- Debian 13 (trixie) amd64 for the prebuilt package; the source builds against
  Qt 6 on other Debian-based releases when the build dependencies are available
- Qt 6: Core, Gui, Widgets, OpenGL, OpenGLWidgets, Concurrent and Network
- OpenGL 3.3 core (software Mesa rendering works)

## Build from source

```sh
sudo apt install build-essential cmake qt6-base-dev libgl1 libegl1
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/panoview
```

To build the Debian package:

```sh
cd build
cpack -G DEB
sudo apt install ./panoview-1.1.1-Linux.deb
```

The package installs `/usr/bin/panoview`, the `/usr/bin/panoviewer` Panostitch
compatibility entry point, the desktop entry, the application icon,
documentation and the sample panoramas under `/usr/share/panoview/Sample 360 panos`.

## Usage

```text
panoview [options] [images...]

  -f, --fullscreen   start in fullscreen
  -w, --windowed     start in a normal window
      --no-splash    skip the splash screen
  -h, --help         show command-line help
  -v, --version      show the version
```

With no image arguments PanoView opens the first bundled sample if one is
available, otherwise it shows the drop/open empty state.

From PanoStitch, launch the installed viewer with the finished panorama path:

```sh
panoview /path/to/finished-panorama.jpg
panoview --windowed /path/to/finished-panorama.jpg
```

PanoStitch 1.0.100.26 detects external 360° viewers by command name; the
installed `panoviewer` wrapper makes it offer (and launch) PanoView. Choose
**Panoviewer** in PanoStitch's 360° viewer control to use it. PanoView remains
fully usable as a standalone application; making it the built-in default for new
Panostitch projects is a Panostitch UI change.

## Controls

| Action | Control |
| --- | --- |
| Look around | Mouse drag, arrow keys, `W` `A` `S` `D` |
| Zoom | Mouse wheel, `+` / `−` |
| Reset view | Double-click, `R`, `Home` |
| Previous / next panorama | `PageUp` / `PageDown`, `[` / `]` |
| Auto-rotation | `Space` or the play/pause button |
| Show / hide filmstrip | `F6` |
| Advanced information | `Ctrl+I` |
| Fullscreen | `F11`; `Esc` leaves fullscreen |
| Remove from filmstrip | X on each thumbnail (file kept) |
| Open panorama(s) | `Ctrl+O` |
| Save default view | `Ctrl+S` |
| Preferences | `Ctrl+,` |
| Exit | `Ctrl+Q` |

## Preferences

`View → Preferences…` controls mouse sensitivity, inertial panning, auto-rotation
speed and resume behaviour, starting in fullscreen and filmstrip visibility.
`View → Show Filmstrip` and `F6` toggle the filmstrip without opening the
preferences dialog.

## Updates

The Update button (and `Help → Check for Updates…`) reads the latest published
GitHub Release of `larrybogo/Panoview` and compares the version in the release's
`panoview_*.deb`/`panoview-*.deb` asset with the running version. If a newer
asset exists, PanoView downloads it to the application cache and offers to install
it. Installation uses `pkexec apt install --reinstall --allow-downgrades`.

The update check uses unauthenticated GitHub API calls. It therefore works only
when the repository and its releases are public; for a private repository (or
when no release has been published) PanoView reports that no public release is
available and offers to open the release page. See
[docs/RELEASING.md](docs/RELEASING.md).

## Project structure

| Path | Purpose |
| --- | --- |
| `src/main.cpp` | Application setup, command line, style and splash |
| `src/mainwindow.*` | Menus, top bar, overlays, filmstrip wiring, preferences, update UI |
| `src/viewer.*` | OpenGL widget, navigation, tiling, texture lifecycle |
| `src/imageloader.*` | Worker-thread decoding, scaling and tile layout |
| `src/shaders.h` | Equirectangular vertex/fragment shaders |
| `src/filmstrip.*` | Numbered lazy-loaded thumbnails and horizontal scrolling |
| `src/theme.*` | PANO SOFTWARE palette, stylesheet and icon tinting |
| `src/preferencesdialog.*` | Saved viewer preferences dialog |
| `src/updater.*` | GitHub release check, download and package install |
| `src/viewstate.h` | Yaw/pitch/FOV sidecar persistence |
| `src/version.h` | Version fallback |
| `src/icons/` | Panostitch UI icons plus the current capture emblem |
| `assets/panoview.png` | PanoView application icon |
| `packaging/panoviewer` | Panostitch-compatible `panoviewer` command wrapper |
| `docs/` | Architecture and release notes |
| `Sample 360  panos/` | Bundled sample panoramas |

## Development notes

- Image decoding happens off the GUI thread with `QImage`; the filmstrip draws
  `QImage` directly and creates no `QPixmap` in a worker. Only on-screen cells
  (plus one cell either side) are decoded, so large folders do not trigger a
  full thumbnail pass.
- `PANOVIEW_TEXTURE_BUDGET_MB` overrides the default 2048 MiB texture budget.
  On hardware drivers that expose NVIDIA/AMD free-memory information the
  automatic budget is half of the reported free VRAM (capped at 4096 MiB);
  software rasterisers keep the stable default. Oversized sources are decoded
  at a reduced size only when the budget requires it.
- `PANOVIEW_UPDATE_URL` and `PANOVIEW_UPDATE_REPO` can point the update checker at
  a local test server or another repository.
- `PANOVIEW_ASSETS` adds an asset search root.
- The architecture is described in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## License

MIT License — see [LICENSE](LICENSE).

Built by Larry Bogo for 360° panorama enthusiasts.

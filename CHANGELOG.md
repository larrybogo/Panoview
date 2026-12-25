# Changelog

## 1.1.2 — 2026-12-25

- New PanoView app/splash icon and dialog/empty-state mark using the new
  landscape artwork.
- New 54×26 topbar emblem with the PanoView room-tour artwork, replacing the
  shared PANO SOFTWARE capture emblem.

## 1.1.1 — 2026-12-25

- Added minimize, maximize/restore and close controls to the fullscreen top bar.
  Windowed mode continues to use the native window title bar. Maximize/restore
  exits fullscreen, and the close control closes PanoView.
- Added a remove X to every filmstrip thumbnail. Removing an item takes it out of
  the current carousel and previous/next navigation while keeping the image file
  on disk. The last remaining item cannot be removed; removed items return when
  the folder is reopened.
- The filmstrip now selects a newly requested image while it is loading rather
  than waiting for the decode and GPU upload to finish.

## 1.1.0 — 2026-12-25

### Viewing and image quality

- Removed the fixed 4096-pixel image restriction.
- Query the GPU's maximum texture size and keep native resolution even when a
  panorama is wider or taller than that limit, using a padded 2D texture array
  of tiles. Tiles overlap by an 8-pixel gutter so filtering has no visible seam.
- Added a texture budget (`PANOVIEW_TEXTURE_BUDGET_MB`, default 2048 MiB). Only
  sources that do not fit the budget are decoded at a reduced size; a failed GPU
  allocation retries at a lower resolution rather than crashing.
- Made the texture budget VRAM-aware on hardware drivers: half of the reported
  free NVIDIA/AMD video memory (capped at 4096 MiB), while software rasterisers
  keep the stable 2048 MiB default. The active budget is shown in the advanced
  information panel.
- Added mipmapping, anisotropic filtering (up to 8×) and corrected texture
  derivatives across the 360° seam.
- Moved decoding and scaling to a worker thread with cancellation. GPU uploads
  happen in small tile-by-tile steps so the interface stays responsive while a
  large image opens.
- Release superseded textures, clean up OpenGL objects on shutdown, and keep the
  previous panorama visible while the next one is being prepared where memory
  allows.
- Improved error messages for missing, unsupported and corrupted images.

### Navigation

- Fixed mouse dragging so it stops immediately when the button is released,
  including when the release is lost through focus changes or the window manager.
- Added double-click reset to the saved default view.
- Added configurable mouse sensitivity and optional inertial panning.
- Zooming is animated with a smoothly interpolated field of view, and the
  movement scale follows the current field of view.
- Added smooth automatic rotation with speed control. Manual navigation
  temporarily suppresses it; the user can choose whether it resumes.
- Saved viewing positions now clamp and validate yaw, pitch and field of view,
  report write failures, and are written atomically.

### Interface

- Adopted the Panostitch 1.0.100.26 visual language: `#111315` canvas,
  `#191c1f` bars, lime `#c3f36a` accent, Segoe UI/system typography, 6px controls
  and the shared icon set.
- Rebuilt the interface with a 54px top bar (brand, File/View/Help menus,
  centred filename, version, Update, auto-rotation and fullscreen controls), a
  numbered filmstrip with asynchronous thumbnails and horizontal scrolling, and
  a 30px status bar.
- Made filmstrip thumbnail decoding visibility-driven: only cells in view (plus
  one cell either side) are decoded and cached. Folders with hundreds of
  panoramas no longer start a full thumbnail decode pass; scrolling loads new
  cells on demand.
- Added an empty state, a drag-and-drop overlay and an optional advanced
  information panel. Yaw, pitch and FOV are no longer shown in the status bar by
  default.
- Added a preferences dialog for mouse sensitivity, inertia, auto-rotation
  speed/resume, fullscreen startup and filmstrip visibility.
- Refreshed the branding to the current PANO SOFTWARE family artwork: a new
  PanoView app/splash icon with the capture emblem and wordmark, the matching
  54×26 topbar emblem, refreshed dialog/empty-state icons, and a 34px footer
  matching Panostitch's proportions.
- Fullscreen hides the top bar after a few seconds of mouse inactivity and
  restores it on movement. Exiting and re-entering fullscreen preserves the
  viewing position.
- Added multi-file opening from the file dialog, command line and drag and drop.
  The filmstrip follows the open folder or the explicit multi-file list.
- Added clear feedback for unsupported files, corrupt images and GPU memory
  limits.
- Added a `/usr/bin/panoviewer` compatibility wrapper so Panostitch 1.0.100.26
  automatically detects and can launch PanoView as an external 360° viewer.

### Updates

- Added a version label and Update button to the top bar, plus
  `Help → Check for Updates…`.
- The update checker compares the running version with the highest-version
  `panoview_*.deb` or `panoview-*.deb` asset in the latest GitHub Release,
  downloads it to the application cache and offers to install it with
  `pkexec apt install --reinstall --allow-downgrades`.
- Errors are reported clearly, including when no public release is available.

### Maintenance

- Removed the PanoStitch-only experimental files that were left in the viewer
  source (`editmode.h`, `inpainter.*`, `inpaint_tripod.py`, their Python
  requirements) and the obsolete backup/debug files. They remain in Git history
  and belong in the Panostitch repository, not PanoView.
- Removed the old logo/icon assets replaced by the family-consistent icon.
- Reworked the CMake build for Qt6 + OpenGL + Qt Network only.
- Updated the desktop entry, packaging and documentation.

## 1.0.3

- Shortened the splash screen to one second.

## 1.0.2

- Fixed width-dependent texture warping and made splash closing reliable.

## 1.0.1

- Fixed the build, packaging and viewer reliability (Qt6-only build, portable
  install paths, sample/icon installation, splash and window controls).

## 1.0.0

- Initial Panoview release.

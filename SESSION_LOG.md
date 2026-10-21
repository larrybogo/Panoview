Panoview Session Log — 2026-09-16

GOAL
Build a complete self-contained .deb for panoview with: fullscreen mode, transparent filmstrip, correct navigation buttons, working File menu, 3-second splash screen, custom window controls (min/max/close), Linux menu visibility.

FINAL STATE (all verified live, no manual intervention)
- .deb: /home/des/panoview-1.0.0/panoview-1.0.0-Linux.deb (9.2MB, built 22:36)
- Binary: /usr/local/bin/panoview
- Desktop entry: /usr/share/applications/panoview.desktop
- Icon: /usr/share/pixmaps/panoview icon.png
- Sample panoramas: /opt/panoview/share/panoview/Sample 360 panos/
- Logo: /opt/panoview/share/panoview/Panoview logo.png

VERIFIED FEATURES
- Fullscreen: window.setWindowState(Qt::WindowFullScreen)
- Filmstrip: transparent QWidget at bottom, full screen width, 140px tall, no scrollbar, thumbnails visible
- Navigation buttons: prev (far left) / next (far right), vertically centered, connected to previousImage()/nextImage()
- File menu: QToolButton "File" (left), dropdown Open Panorama (Ctrl+O)/Save Default View (Ctrl+S)/Exit (Ctrl+Q), loadImage works
- Window controls: minimize/maximize/close (right side, black icons, red X), connected to showMinimized/showFullScreen/quit
- Splash: 3s display (fadeTimer->start(3000)), 3s fade, click-to-close via SplashClickFilter
- CPU usage: 7-18% (vsync setSwapInterval(1) in Viewer constructor)
- Drag/move panorama: mousePressEvent/mouseMoveEvent working
- Desktop menu visibility: panoview appears in Debian app list
- Auto-load sample: first .jpg in sample dir loads on startup

KEY SOURCE FILES MODIFIED
- /home/des/panoview-1.0.0/src/main.cpp — QGridLayout, top panel, buttons, splash, connections
- /home/des/panoview-1.0.0/src/viewer.cpp — vsync in constructor, drag/navigation methods
- /home/des/panoview-1.0.0/src/filmstrip.h — transparent styling (not modified recently, working as-is)
- /home/des/panoview-1.0.0/CMakeLists.txt — installs binary, samples, icon, desktop entry
- /home/des/panoview-1.0.0/panoview.desktop — Exec=panoview, Icon=/usr/share/pixmaps/panoview icon.png

INSTALL/REBUILD COMMAND
cd /home/des/panoview-1.0.0/build && make -j$(nproc) && rm -f panoview-1.0.0-Linux.deb && cpack -G DEB && cp panoview-1.0.0-Linux.deb /home/des/panoview-1.0.0/panoview-1.0.0-Linux.deb && sudo dpkg -i /home/des/panoview-1.0.0/panoview-1.0.0-Linux.deb

NOTES
- User requested dpkg -i be run automatically after every build/change
- User requested no interaction during fixes
- Splash logo path: /opt/panoview/share/panoview/Panoview logo.png (must NOT be missing on fresh install)
- Top panel layout: File at far LEFT, min/max/close at far RIGHT (fixed: QHBoxLayout with addStretch() in grid-managed topBar)
- Min/max/close were stuck at top-left due to floating topBar not responding to addStretch(); fixed by putting topBar in QGridLayout
- Filmstrip was temporarily wrapped in QScrollArea causing visibility issues; reverted to plain QWidget
- 2026-09-17: Fixed degraded image loading (blurred images): added image downscaling (MAX_DIM 4096) in viewer.cpp, glPixelStorei(GL_UNPACK_ALIGNMENT, 1), glDisable(GL_DEPTH_TEST), image.constBits()
- 2026-09-17: Fixed high-CPU 30-second delay: filmstrip now uses ClickableLabel with async single-image loading (addSingleImage); file-only filmstrip strategy — only loads thumbnails for explicitly opened images, no full folder scan
- 2026-09-17: Filmstrip thumbnails now clickable (ClickableLabel mousePressEvent)
- 2026-09-17: .deb rebuilt with QtConcurrent dependency and all fixes included; binary at /usr/local/bin/panoview (310304 bytes)

===============================================================
Panoview Session Log — 2026-09-17 (evening) — BLUE GAP FIX
===============================================================

PROBLEM
Panorama did not fill the frame: a blue/grey area occupied roughly the top 1/3
of the window, above the image. Filmstrip was to remain at the bottom on a
transparent background (working; must not be disturbed).

ROOT CAUSE (the real one)
main.cpp used a QGridLayout where the Viewer AND the FilmStrip were both placed
in the same grid cell (rows 1-2). The layout reserved 140px for the filmstrip,
shrinking the Viewer's actual drawing area. The uncovered region showed the
OpenGL clear color (dark blue-ish), which appeared as the "blue gap" at the top.
Earlier pitch offsets (pitch=-0.3, -0.6) only masked it — not a real fix.

SECONDARY BUG (why the .deb never updated for hours)
While removing the old grid addWidget() lines, the `prevBtn` QToolButton
declaration was accidentally deleted, leaving `prevBtn->raise()` orphaned. This
caused main.cpp to FAIL COMPILATION every time. make/cpack errored out silently,
so the stale 18:22 .deb stayed on disk. Every `sudo dpkg -i` reinstalled the SAME
old broken binary — which is why the blue gap persisted through many installs.

THE FIX (src/main.cpp)
- Replaced QGridLayout with QVBoxLayout containing ONLY the Viewer -> viewer
  fills 100% of the central widget / frame.
- FilmStrip and topBar reparented to the Viewer as absolute OVERLAYS (no longer
  in any layout), so they never reduce the Viewer's drawing area.
- Added a layoutOverlays() lambda + ResizeRelay event filter on the viewer:
  topBar pinned to top (full width, 36px), filmStrip pinned to bottom
  (full width, 140px), nav buttons vertically centered. Re-runs on Resize/Show.
- Restored the accidentally-deleted `prevBtn` declaration.
- Reverted the pitch hack: loadImage() default is back to yaw=0 pitch=0 fov=90.

VERIFIED
- make exit 0 (clean compile).
- Live screenshot on DISPLAY=:0: panorama fills the full frame to the top edge,
  NO blue/grey gap, filmstrip at bottom, nav arrows on sides. User confirmed
  "yes perfect!".
- .deb rebuilt at 18:47 (9.24 MB) with the corrected binary; backed up as
  panoview-1.0.0-Linux_backup_20260917_1849.deb.

INSTALL COMMAND
sudo dpkg -i /home/des/panoview-1.0.0/panoview-1.0.0-Linux.deb

LESSON
Always confirm `make`/`cpack` EXIT CODE 0 before trusting a rebuilt .deb. A silent
compile failure leaves the old package in place and makes it look like a fix
"didn't land" when it simply never built.

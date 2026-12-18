# Panoview - 360 Degree Panorama Viewer

A lightweight, open-source 360-degree panorama viewer built with Qt6 and OpenGL. View equirectangular images with smooth mouse controls, keyboard shortcuts, and a clean interface.

## Key Features

- **Full-Screen 360° Viewing**: View panoramic images with smooth mouse drag controls
- **Intuitive Navigation**:
  - Left/Right arrow keys: pan horizontally
  - Up/Down arrow keys: tilt vertically
  - Mouse wheel: zoom in/out
  - WASD keys: fine-tune view
- **Image Management**:
  - Open equirectangular images via File menu or drag-and-drop
  - Navigate between images in a folder
  - Save your current viewing position as default view
- **Minimalist Interface**: No distracting UI elements - just the panorama
- **Cross-Platform**: Works on Linux (Debian-based systems)

## Installation

### From Source

1. Clone the repository:
   ```bash
   git clone https://github.com/larrybogo/Panoview.git
   cd Panoview
   ```

2. Install the build dependencies (Qt6 only; the viewer does not use OpenCV):
   ```bash
   sudo apt install build-essential cmake qt6-base-dev libgl1 libegl1
   ```

3. Build the project:
   ```bash
   cmake -S . -B build
   cmake --build build -j
   ```

4. Run the application:
   ```bash
   ./build/panoview
   ```

5. (Optional) Build a .deb package:
   ```bash
   cd build && cpack -G DEB
   ```

The package installs `/usr/bin/panoview`, its icon, desktop entry and samples under `/usr/share/panoview`.

### From a package

Install the built package with:

```bash
sudo dpkg -i build/panoview-1.0.2-Linux.deb
```

## Usage

1. Launch Panoview (via desktop icon or command line)
2. Click "File" → "Open Panorama..." to load an image
3. Use mouse drag to rotate the view
4. Use keyboard shortcuts for additional controls (see menu for details)
5. Use "Save Default View" to set your preferred starting position

## Project Structure

- `src/` - Source code
- `icons/` - Application icons
- `Sample 360 panos/` - Sample panoramic images for testing
- `Screenshots/` - Application screenshots
- `panoview.desktop` - Desktop entry for Linux

## Notes

- The viewer loads very large panoramas but displays them at up to 4096×4096, which keeps the GL texture to a safe size.
- The optional `src/inpaint_tripod.py` helper is separate and still requires OpenCV/numpy; it is not part of the viewer build.

## License

MIT License - see the LICENSE file for details.

## Contact

Built by Larry Bogo for 360 panorama enthusiasts.

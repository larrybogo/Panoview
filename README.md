# Panoview - 360 Degree Panorama Viewer

A lightweight, open-source 360-degree panorama viewer built with Qt6 and OpenCV. View equirectangular images with smooth mouse controls, keyboard shortcuts, and a clean interface.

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

### From Source (Recommended for latest version)

1. Clone the repository:
   ```bash
   git clone https://github.com/larrybogo/Panoview.git
   cd Panoview
   ```

2. Install dependencies:
   ```bash
   sudo apt install build-essential cmake libqt6core6 libqt6gui6 libqt6widgets6 libqt6opengl6 \
   libopencv-dev libgl1-mesa-glx
   ```

3. Build the project:
   ```bash
   mkdir build && cd build
   cmake ..
   make
   ```

4. Run the application:
   ```bash
   ./panoview
   ```

### From Pre-built Package

Download the latest .deb package:
- [panoview-1.0.0-Linux.deb](https://github.com/larrybogo/Panoview/releases/latest)

Install with:
```bash
sudo dpkg -i panoview-1.0.0-Linux.deb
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

## License

MIT License - see LICENSE file for details

## Contact

Built by Larry Bogo for 360 panorama enthusiasts.
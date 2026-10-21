DEBIAN REPLICATION GUIDE — Laptop A → Laptop B
===================================================
NOTE: VM references (tiny10, virsh, libvirt, external drives) are leftover cruft from an old setup — IGNORE these.

=== BASE SYSTEM ===
- Distribution: Debian 13 (bookworm, trixie-based)
- Kernel: AMD64 with amd64-microcode
- Shell: bash (default)
- User: des / UID:1000 / Home: /home/des
- Desktop: Cinnamon (installed manually, not default GNOME)
- Session manager: sddm (display-manager.service points to sddm)

=== KEY APT PACKAGES (non-default — installed by user) ===
- Cinnamon desktop: cinnamon, cinnamon-core, cinnamon-session, cinnamon-settings-daemon
- Tools: cmake, build-essential, git, python3, python3-pip, 7zip, adb, aircrack-ng, aria2
- Editors/IDE: vim, gedit, code (likely VS Code from repo)
- Apps: vlc, gimp, inkscape (check individually — installed via .deb/flatpak)
- Security: clamav, clamav-base, clamtk, bleachbit, aircrack-ng
- Wine: wine, wine32, wine64, fonts-wine, libwine
- Flatpak: flatpak, libflatpak0, gnome-software-plugin-flatpak
- Browser: vivaldi (Flatpak version, not .deb version)
- ChatGPT: chatgpt (OpenAI official .deb package installed)
- Artcraft: artcraft-launcher
- VM-related (IGNORE): virsh, libvirt-clients, qemu, open-iscsi, iscsi (cruft — do NOT install)

=== INSTALL COMMAND ===
```bash
sudo apt install -y cmake build-essential git python3 python3-pip 7zip adb aria2 \
  aircrack-ng clamav clamav-base clamtk bleachbit \
  wine wine32 wine64 fonts-wine libwine \
  flatpak libflatpak0 gnome-software-plugin-flatpak \
  cinnamon cinnamon-core cinnamon-session cinnamon-settings-daemon \
  libopencv-dev libqt6core6 libqt6gui6 libqt6widgets6 libqt6opengl6
```

=== FLATPAK APPS (installed) ===
Install via: `flatpak remote-add --if-not-exists flathub https://flathub.org/repo/flathub.flatpakrepo`

- Vivaldi: `flatpak install flathub com.vivaldi.Vivaldi`
- Bottles: `flatpak install flathub com.usebottles.bottles`
- RustDesk: `flatpak install flathub com.rustdesk.RustDesk`
- Simplenote: `flatpak install flathub com.simplenote.Simplenote`
- Pinta: `flatpak install flathub com.github.PintaProject.Pinta`
- XnView MP: `flatpak install flathub com.xnview.XnViewMP`
- Betterbird: `flatpak install flathub eu.betterbird.Betterbird`
- FreeTube: `flatpak install flathub io.freetubeapp.FreeTube`
- SphereView: `flatpak install flathub io.github.dynobo.sphereview`
- LocalSend: `flatpak install flathub org.localsend.localsend_app`
- Flatpak platforms (auto-installed): GNOME Platform 49/50/51, Freedesktop SDK 25.08/26.08, Mesa 26.2.2/26.2.4, text codecs extra

=== WINE APPS ===
- .wine directory exists with Program Files and ProgramData folders
- Installed via Flatpak (Bottles) and APT (wine64)
- Wine apps should be installed inside Bottles (Flatpak version preferred)
- .deb file `openjdk.deb` (0.01 MB) exists in ~/ — possibly leftover cruft

=== CUSTOM USER APPS ===
- panoview-1.0.0 (custom 360 panorama viewer, built with Qt6 + OpenCV): source at ~/panoview-1.0.0/
  - .deb package: panoview-1.0.0-Linux.deb (9.2 MB) installed in /usr/local/bin/
  - .desktop file at /usr/share/applications/ (StartupWMClass=panoview)
  - Source code includes shaders.h, viewer.cpp, main.cpp, filmstrip.h, inpainter files
- chatgpt .deb package installed (from openrouter/openai)

=== ENVIRONMENT / SHELL (from .bashrc) ===
Aliases (set in bashrc):
- ls --color=auto
- airmon=airmon-ng (wireless audit)
Custom exports:
- PATH includes /home/des/.local/bin
- LIBVIRT_DEFAULT_URI (VM-related — IGNORE / leftover cruft)
OpenRouter settings (API keys):
- OPENROUTER_API_KEY (sk-or-...48bf) — active
- ANTHROPIC_BASE_URL=https://openrouter.ai/api
These are for chat/app building. Replicate if needed, else skip.

=== SYSTEMD CUSTOM SERVICES ===
- ollama.service (AI service, may be leftover cruft — check)
- fix-bluetooth.service (custom fix)
- display-manager.service → sddm (not gdm/lightdm)
- hibernate/sleep targets linked to /dev/null (disabled)
- smartd.service → smartmontools (disk monitoring)

=== DEFAULTS / CUSTOM CONFIGS ===
- .bashrc: 3989 bytes (custom aliases, exports)
- .profile: 927 bytes (standard)
- .xinitrc: NOT present (ignores X startup customization)
- .xsession: NOT present
- /etc/default/: 34 files (grub, keyboard, bluetooth, tailscaled, etc.)
- Cinnamon desktop selected (not default GNOME)
- Flatpak apps installed both system-wide and user-level (Bottles is user-level, others system-level)

=== REPLICATION STEPS FOR NEW LAPTOP ===
1. Install Debian base (same version/architecture)
2. Apply APT package list
3. Add Cinnamon desktop and Flatpak support
4. Install Flatpak apps list above
5. Set up Wine (install via APT, not Flatpak — Flatpak Bottles handles Wine apps)
6. Copy panoview source and rebuild/reinstall .deb
7. Create same .bashrc aliases if needed
8. Configure OpenRouter keys in environment (only if needed for chat/building)
9. Ignore VM/libvirt setup (cruft removed)
10. Add custom desktop entry for panoview (StartupWMClass=panoview)

=== WHAT TO IGNORE ===
- VM-related packages (virsh, libvirt, qemu, open-iscsi, iscsi, tiny10 VM)
- VM setup references (external drive passthrough, libvirt workflows, win10-virtual)
- Leftover .deb (openjdk.deb) in ~/ — likely cruft
- VM environment variables (LIBVIRT_DEFAULT_URI)
- Disabled hibernate/sleep targets (if not needed, skip or keep disabled)

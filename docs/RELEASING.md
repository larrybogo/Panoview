# Releasing PanoView

## Version

The version is defined in two places and must match:

- `CMakeLists.txt`: `project(panoview VERSION x.y.z ...)` (this becomes
  `PANOVIEW_VERSION`, the application version and the Debian package version).
- `src/version.h`: the fallback `#define PANOVIEW_VERSION "x.y.z"`.

Also update `README.md`, `install.txt` and `CHANGELOG.md`.

The in-app version label and the update check use `PANOVIEW_VERSION`. The update
checker compares it with the version embedded in a release asset name.

## Build and package

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
cd build
cpack -G DEB
```

Expected package: `panoview-x.y.z-Linux.deb` (CPack's Debian output).

Check the package contents before publishing:

```sh
dpkg-deb -c panoview-x.y.z-Linux.deb
```

The release asset accepted by the update checker must match one of these names:

- `panoview_x.y.z_amd64.deb` (family-style)
- `panoview-x.y.z-Linux.deb` (CPack output)

Only the highest version among matching `.deb` assets is considered.

## Publish the release

The in-app update check uses the GitHub API endpoint:

```
https://api.github.com/repos/larrybogo/Panoview/releases/latest
```

and downloads the `browser_download_url` from the latest non-draft release.
Therefore:

1. Publish a GitHub Release (not only a tag) with the `.deb` attached.
2. The repository and release must be public for unauthenticated update checks
   to work. For a private repository, the viewer reports that no public release
   is available.
3. The asset name must contain a parseable version after `panoview_`/`panoview-`.

Recommended release steps:

```sh
git tag vX.Y.Z
git push origin master vX.Y.Z
```

Then upload the built `.deb` as a release asset on GitHub.

## Testing the updater locally

Point the checker at a local server:

```sh
mkdir -p /tmp/panoview-update/releases
# serve a release JSON at /releases/latest and a dummy .deb at the asset URL
python3 -m http.server 18080 --bind 127.0.0.1 --directory /tmp/panoview-update
PANOVIEW_UPDATE_URL=http://127.0.0.1:18080/releases/latest panoview --windowed
```

The JSON must contain `tag_name`, `name`, `body`, `html_url` and an `assets`
array whose entries have `name`, `browser_download_url` and `size`.

Use an unused port; 8765 is Panostitch's default local server port.

The package installation step uses `pkexec` and should be tested on a machine
with a running polkit authentication agent. The download and the install
prompt can be exercised without installing by closing the download prompt.

## Manual verification checklist

- Clean build with Qt 6 and no OpenCV/Python runtime available.
- Load the bundled 6144 × 3072 samples and confirm the advanced panel shows the
  full source resolution (not a 4096 limit).
- Load a panorama wider than `GL_MAX_TEXTURE_SIZE` and confirm the advanced panel
  shows multiple layers and the log reports a tiled upload.
- Check a GPU budget below the image size by setting
  `PANOVIEW_TEXTURE_BUDGET_MB`; confirm the image is decoded smaller and still
  opens.
- Drag and release; confirm movement stops. Move the pointer after release and
  confirm the view does not continue panning.
- Double-click and confirm the saved composition returns.
- Wheel/press `+`/`−` and confirm FOV animates without jumps.
- Start auto-rotation with Space; confirm the play button becomes pause and yaw
  advances. Perform a manual navigation and confirm the configured resume
  behaviour.
- Toggle the filmstrip with F6 and via View → Show Filmstrip.
- Enter fullscreen with F11, leave with Esc and confirm the viewing position is
  unchanged. Let the top bar auto-hide and restore it by moving the mouse.
- Drag one or more images onto the viewer; confirm the overlay and load.
- Drop an unsupported file and a corrupt image; confirm clear messages.
- Open multiple files (dialog and command line); confirm navigation and filmstrip
  use that list.
- Run `panoview /path/to/image.jpg` and confirm it opens immediately.
- Update check against a real public release and a local mock release; confirm
  the version comparison, release notes, download and error messages.
- Build the `.deb`, inspect its contents, and install it on a test system.
- Confirm shutdown releases the viewer and that opening many large panoramas
  does not grow memory without bound (release textures when switching).

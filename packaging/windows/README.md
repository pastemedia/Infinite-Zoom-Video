# Windows x64 offline installer

The 6.0.0 MSI embeds its cabinet and installs per user into
`%LOCALAPPDATA%\Programs\OmegaInfiniteZoom\6.0.0`. Windows Installer creates the Start menu shortcut
and the Open With entry for .ozmp. Use Installed apps to repair or uninstall.
Keep projects outside that directory. This development MSI is unsigned.

## Build

Use a clean Debian 13 amd64 checkout with no spaces in the build path.

```sh
apt-get install ca-certificates curl xz-utils zstd make gcc pkg-config nasm \
  g++-mingw-w64-ucrt64 binutils-mingw-w64-ucrt64 ninja-build python3 python3-venv wixl msitools
python3 -m venv build-env
. build-env/bin/activate
pip install cabarchive
bash packaging/windows/build.sh
```

The build downloads checksummed MSYS2 UCRT64 binary packages and FFmpeg source.
The cache defaults to build/windows-sdk. Set OMEGA_CACHE to an absolute directory
containing the archives for offline rebuilds. A clean build requires an empty
build/win. Never reuse a staging folder across releases. Change the MSI version
for any published payload change. The ProductCode is derived from that version.

The build targets the Windows Universal CRT. The cross compiler is GCC 14.2.
The Qt 6.12.1 editor uses dynamically linked Qt, libarchive, WebP and MinGW
runtime libraries. stage.py walks PE imports recursively for the app, helpers
and explicitly loaded plugins. Only Windows inbox libraries may remain in the
printed list of system imports. Verify this list whenever packages change.
The installer ships component notices, checksums, examples and qt.conf.
FFmpeg only needs local PNG and WAV input, H.264, AAC, MP4, VP9, Opus, WebM, and raw frames over a pipe.
The VP9 superframe filters and pipe are required for muxing and verification.

## Test the exact artifact

On a disposable clean Windows x64 user profile, run from PowerShell with an
absolute path to the installer. Its .sha256 file must be alongside it.

```powershell
./packaging/windows/test-installer.ps1 -Installer C:\Downloads\OmegaZoom-6.0.0-Windows-x64.msi
```

The test temporarily limits PATH to system directories, installs the MSI,
checks all files, verifies motion preview, template reuse, automatic journey generation, expansion, batch export, Canal playback, frame caching, alignment and feature detection, Window perspective editing and project integrity, runs the normal Windows GUI, edits a scale and tests undo/redo,
reopens a portable project, tests waveform playback using a virtual device and verifies 300-frame VP9/Opus and H.264/AAC renders with camera keys and captions. It exercises MSI
repair and uninstallation, then checks that the external project survived.
With the 0.2.0, 1.0.0, 1.0.1, 1.1.0, 1.2.0, 1.3.0, 1.4.0, 1.5.0, 1.6.0, 1.7.0, 1.8.0, 1.8.1, 1.9.0, 2.0.0 or 2.1.0 MSI and checksum alongside the new installer it also tests upgrade and file integrity. Use PowerShell 7. It refuses to run if a previous installation is present. Run it in a clean
working directory. The windows-x64 distribution branch runs this test through
the workflow in check-installer.yml. The MSVC build on main is a separate
source compatibility check.

For a signed build install osslsigncode and set OMEGA_PFX and OMEGA_PASSWORD_FILE to private files outside the checkout. Set OMEGA_TIMESTAMP_URL to the publisher’s HTTPS RFC 3161 service. Build on a clean host. The script verifies the signed executable before hashing the payload, then signs and verifies the MSI before computing the checksum. Leaving all three variables unset produces an unsigned development build. Check both signatures on Windows with Get-AuthenticodeSignature before release.

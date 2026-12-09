#!/usr/bin/env bash
# Install the built bundle on macOS or Linux.   Usage: sudo ./installer/install.sh [path/to/CoGemPro.ofx.bundle]
set -e
BUNDLE="${1:-build/CoGemPro.ofx.bundle}"
[ -d "$BUNDLE" ] || { echo "Bundle not found: $BUNDLE (build first)"; exit 1; }
case "$(uname -s)" in
  Darwin) DEST="/Library/OFX/Plugins" ;;
  Linux)  DEST="/usr/OFX/Plugins" ;;
  *) echo "Unsupported OS (use the Windows installer)"; exit 1 ;;
esac
mkdir -p "$DEST"
rm -rf "$DEST/CoGemPro.ofx.bundle"
cp -R "$BUNDLE" "$DEST/"
# DaVinci Resolve caches the plug-ins' menus (OFXPluginCacheV2.xml); deleting it makes Resolve re-read them (macOS; Blackmagic
# documents no location for Linux)
if [ "$(uname -s)" = "Darwin" ]; then
  U="${SUDO_USER:-$USER}"
  H=$(dscl . -read "/Users/$U" NFSHomeDirectory 2>/dev/null | awk '{print $2}')
  [ -n "$H" ] && rm -f "$H/Library/Application Support/Blackmagic Design/DaVinci Resolve/OFXPluginCacheV2.xml"
fi
echo "Installed to $DEST. Restart DaVinci Resolve."

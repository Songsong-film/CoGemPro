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
echo "Installed to $DEST. Restart DaVinci Resolve."

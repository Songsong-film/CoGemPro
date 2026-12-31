#!/usr/bin/env bash
# Builds dist/CoGemPro-1.5.0.1.pkg from build/CoGemPro.ofx.bundle (run on macOS).
#   CODESIGN_IDENTITY  : "Developer ID Application: Name (TEAMID)"  -> signs the plug-in bundle (hardened runtime, timestamp)
#   INSTALLER_IDENTITY : "Developer ID Installer: Name (TEAMID)"    -> signs the .pkg
# Without them the bundle is only ad-hoc signed and the package is unsigned (Gatekeeper will warn).
set -e
cd "$(dirname "$0")/../.."
VERSION=1.5.0.1
STAGE=$(mktemp -d)
cp -R build/CoGemPro.ofx.bundle "$STAGE/"
if [ -n "${CODESIGN_IDENTITY:-}" ]; then
  codesign --force --deep --options runtime --timestamp -s "$CODESIGN_IDENTITY" "$STAGE/CoGemPro.ofx.bundle"
  codesign --verify --deep --strict --verbose=2 "$STAGE/CoGemPro.ofx.bundle"
else
  codesign --force --deep -s - "$STAGE/CoGemPro.ofx.bundle"
fi
# postinstall: delete DaVinci Resolve's OFX plug-in cache of the logged-in user, so Resolve re-reads the plug-in's menus
SCRIPTS=$(mktemp -d)
cat > "$SCRIPTS/postinstall" <<'PI'
#!/bin/bash
U=$(stat -f%Su /dev/console 2>/dev/null)
if [ -n "$U" ] && [ "$U" != "root" ]; then
  H=$(dscl . -read "/Users/$U" NFSHomeDirectory 2>/dev/null | awk '{print $2}')
  [ -n "$H" ] && rm -f "$H/Library/Application Support/Blackmagic Design/DaVinci Resolve/OFXPluginCacheV2.xml"
fi
exit 0
PI
chmod +x "$SCRIPTS/postinstall"
mkdir -p dist
SIGN_ARGS=()
if [ -n "${INSTALLER_IDENTITY:-}" ]; then SIGN_ARGS=(--sign "$INSTALLER_IDENTITY" --timestamp); fi
pkgbuild --root "$STAGE" --scripts "$SCRIPTS" --identifier com.cogem.CoGemPro --version "$VERSION" \
         --install-location "/Library/OFX/Plugins" ${SIGN_ARGS[@]+"${SIGN_ARGS[@]}"} "dist/CoGemPro-$VERSION.pkg"
echo "Created dist/CoGemPro-$VERSION.pkg"

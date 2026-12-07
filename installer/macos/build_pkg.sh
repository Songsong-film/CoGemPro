#!/usr/bin/env bash
# Builds dist/CoGemPro-1.0.0.pkg from build/CoGemPro.ofx.bundle (run on macOS).
#   CODESIGN_IDENTITY  : "Developer ID Application: Name (TEAMID)"  -> signs the plug-in bundle (hardened runtime, timestamp)
#   INSTALLER_IDENTITY : "Developer ID Installer: Name (TEAMID)"    -> signs the .pkg
# Without them the bundle is only ad-hoc signed and the package is unsigned (Gatekeeper will warn).
set -e
cd "$(dirname "$0")/../.."
VERSION=1.0.0
STAGE=$(mktemp -d)
cp -R build/CoGemPro.ofx.bundle "$STAGE/"
if [ -n "${CODESIGN_IDENTITY:-}" ]; then
  codesign --force --deep --options runtime --timestamp -s "$CODESIGN_IDENTITY" "$STAGE/CoGemPro.ofx.bundle"
  codesign --verify --deep --strict --verbose=2 "$STAGE/CoGemPro.ofx.bundle"
else
  codesign --force --deep -s - "$STAGE/CoGemPro.ofx.bundle"
fi
mkdir -p dist
SIGN_ARGS=()
if [ -n "${INSTALLER_IDENTITY:-}" ]; then SIGN_ARGS=(--sign "$INSTALLER_IDENTITY" --timestamp); fi
pkgbuild --root "$STAGE" --identifier com.openfilm.FilmEmulator --version "$VERSION" \
         --install-location "/Library/OFX/Plugins" ${SIGN_ARGS[@]+"${SIGN_ARGS[@]}"} "dist/CoGemPro-$VERSION.pkg"
echo "Created dist/CoGemPro-$VERSION.pkg"

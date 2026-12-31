#!/usr/bin/env bash
# Builds dist/cogem-pro_1.5.0.1_amd64.deb (run on Linux)
set -e
cd "$(dirname "$0")/../.."
V=1.5.0.1
S=$(mktemp -d)
mkdir -p "$S/usr/OFX/Plugins" "$S/DEBIAN" dist
cp -R build/CoGemPro.ofx.bundle "$S/usr/OFX/Plugins/"
cat > "$S/DEBIAN/control" <<CTL
Package: cogem-pro
Version: $V
Architecture: amd64
Maintainer: CoGem Pro <noreply@example.com>
Description: CoGem Pro OpenFX plugin for DaVinci Resolve
CTL
dpkg-deb --build "$S" "dist/cogem-pro_${V}_amd64.deb"

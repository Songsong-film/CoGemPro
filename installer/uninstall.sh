#!/usr/bin/env bash
set -e
case "$(uname -s)" in
  Darwin) rm -rf "/Library/OFX/Plugins/CoGemPro.ofx.bundle" ;;
  Linux)  rm -rf "/usr/OFX/Plugins/CoGemPro.ofx.bundle" ;;
esac
echo "Removed."

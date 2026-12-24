#!/usr/bin/env bash
# Loads the built plug-in in a mock OpenFX host and tests what CoGemPro.cpp does: parameters, Looks, greyed-out controls, CPU
# rendering, LUT Generator (tests/ofx_mock). Linux / macOS.
#   bash tests/run_plugin_tests.sh <openfx SDK> <CoGemPro.ofx>
set -e
SDK="${1:?openfx SDK folder}"; OFX="${2:?built CoGemPro.ofx}"
SDK="$(cd "$SDK" && pwd)"; OFX="$(cd "$(dirname "$OFX")" && pwd)/$(basename "$OFX")"
cd "$(dirname "$0")/.."
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
g++ -std=c++14 -O2 -Wall -Wextra -pthread -I"$SDK/include" tests/ofx_mock/test_plugin.cpp -o "$T/t" -ldl
TEST_TMP="$T" "$T/t" "$OFX"

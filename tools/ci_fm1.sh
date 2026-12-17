#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The firmware for the FM-1 from nothing but this repository and fixed versions of what it is built with:
#   tools/ci_fm1.sh  ->  build/release/orrery.fwsc
# For .github/workflows/release.yml. It fetches Felucca (its hardware layer, and the update loader, built here), checks
# both, and runs build_fm1.sh. JieLi's toolchain and SDK have to be there (JIELI_TOOLCHAIN, AC79_SDK; build_fm1.sh).
set -e
cd "$(dirname "$0")/.."
PY="${PYTHON:-python3}"
FELUCCA_TAG=v1.8.3
FELUCCA_COMMIT=389ab2b6a846121fef64dbff28dd05357e82aa52
LOADER_SHA256=3dcbefa7d80ba143dce55ed44e899154b003e9ea8ff0ca4c4eabc07b9d2e0273   # the one on the FM-1s orrery was tried on
F="$(pwd)/build/felucca"
rm -rf "$F" build/fm1 build/release
mkdir -p build/release
git clone -q -c advice.detachedHead=false --depth 1 --branch "$FELUCCA_TAG" https://github.com/hugelton/Felucca.git "$F"
[ "$(git -C "$F" rev-parse HEAD)" = "$FELUCCA_COMMIT" ] || { echo "ci_fm1: Felucca's $FELUCCA_TAG is not $FELUCCA_COMMIT"; exit 1; }
git -C "$F" submodule update -q --init firmware/bsp   # (at the commit Felucca links)
export JIELI_TOOLCHAIN="${JIELI_TOOLCHAIN:-$HOME/.jieli/toolchain}" AC79_SDK="${AC79_SDK:-$HOME/fw-AC79_AIoT_SDK}"
(cd "$F" && "$PY" -c 'import sys; sys.path.insert(0, "tools"); import build; build.build_loader()')
"$PY" - "$F/build/loader/ota.bin" "$LOADER_SHA256" <<'PY'
import hashlib, sys
got = hashlib.sha256(open(sys.argv[1], "rb").read()).hexdigest()
if got != sys.argv[2]:
    sys.exit(f"ci_fm1: the update loader is {got}, not the one orrery was tried with")
PY
FELUCCA="$F" PYTHON="$PY" ./build_fm1.sh
cp build/fm1/orrery.fwsc build/release/

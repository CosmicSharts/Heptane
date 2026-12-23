#!/bin/bash
set -euo pipefail
cmake -S /src/desktop -B /build/desktop -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DLTO=OFF > /build/cmake.log 2>&1 || { tail -30 /build/cmake.log; exit 1; }
ninja -C /build/desktop -k0 -j6 "$@" > /build/ninja.log 2>&1 || true
grep -E "error|warning: unused|undefined|^/src.*(error|warning)|multiple definition" /build/ninja.log | grep -v missing-field | head -${LINES_MAX:-60} || true
ninja -C /build/desktop -n | tail -1

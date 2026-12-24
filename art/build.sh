#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
root=${1:-/build/art/root} share=${1:-/build/art/root}/usr/share
python3 icons.py $root
python3 paint.py $share/heptane
python3 paint.py $share/heptane logon dawn aurora dunes lagoon meadow
for s in extras boot sounds; do python3 $s.py $root; done
python3 studio/pack.py theme render $share/icons/Heptane
python3 studio/pack.py orbs render/orb $share/heptane

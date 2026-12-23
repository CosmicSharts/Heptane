#!/bin/bash
set -euo pipefail
mkdir -p /build/debs /build/dl && cd /build/dl
craft() {
  local app=$1 v=$2 base=https://github.com/storytold/$1/releases/download/v$2 f=$1-$2-linux-x86_64.deb
  mkdir -p $app && cd $app
  curl -fsSLO "$base/$f" -O "$base/$f.asc" -O "$base/release-signing-key.asc" -O "$base/SHA256SUMS.txt"
  export GNUPGHOME=$PWD/gpg; install -d -m700 gpg
  gpg -q --batch --import release-signing-key.asc
  gpg --batch --verify $f.asc $f 2>&1 | grep -E 'Good signature|BAD|key fingerprint|Primary'
  grep " \*\?$f\$" SHA256SUMS.txt | sha256sum -c -
  cp $f /build/debs/
}
( craft wordcraft 0.22.0 ) & ( craft gridcraft 0.20.0 ) & ( craft deckcraft 0.20.0 ) &
( curl -fsSL -o selawik.zip https://github.com/microsoft/Selawik/releases/download/1.01/Selawik_Release.zip && unzip -qo selawik.zip -d selawik ) &
( curl -fsSL -o mozilla.asc https://packages.mozilla.org/apt/repo-signing-key.gpg ) &
( curl -fsSL -o mozillateam.asc 'https://keyserver.ubuntu.com/pks/lookup?op=get&search=0x738BEB9321D1AAEC13EA9391AEBDF4819BE21867' ) &
( cd /build && apt-get source -qq kwin >/dev/null 2>&1; ls -d /build/kwin-*/ ) &
wait
ls -la /build/debs /build/dl /build/dl/selawik

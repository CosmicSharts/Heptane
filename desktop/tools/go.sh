#!/bin/bash
bash /src/desktop/dev.sh > /build/dev.out 2>&1
if ! tail -1 /build/dev.out | grep -q "no work"; then grep -v "^ninja\|Linking" /build/dev.out; exit 1; fi
grep -E "warning" /build/dev.out | head -5
bash /src/desktop/tools/stage.sh root || exit 1
bash /src/desktop/tools/stage.sh start ${1:-3}
grep -vE "xkbcommon|ortal|fuse|real time|^$|dbus-daemon|pw.conf|PipeWire|deprecated|explicitly states|user scope" /build/stage/log | tail -${LOG:-15}
ps -eo user,rss,args | grep -E "bin/heptane|kwin_wayland --" | grep -vE "grep|defunct|bash|dbus-run"

#!/bin/bash
S=/build/stage
case $1 in
  root)
    id tester >/dev/null 2>&1 || useradd -m -u 1001 -s /bin/bash -c "Alex" tester
    ninja -C /build/desktop install >/build/install.log 2>&1 || { tail -5 /build/install.log; exit 1; }
    cp -r /build/art/root/. /; cp -r /src/system/. /; chmod 755 /usr/bin/heptane; install -D -o tester /etc/skel/.config/kglobalshortcutsrc /home/tester/.config/kglobalshortcutsrc
    [ -e /usr/lib/locale/locale-archive ] || { apt-get install -y locales >/dev/null 2>&1; locale-gen en_US.UTF-8 >/dev/null; }
    for d in /build/debs/*.deb; do [ -e /build/$(basename $d).in ] || { dpkg -i --force-depends $d >/dev/null 2>&1; touch /build/$(basename $d).in; }; done
    chown -R root:root /etc/xdg /etc/fonts /etc/skel
    mkdir -p $S/run /tmp/.X11-unix && chmod 1777 /tmp/.X11-unix && chown -R tester $S /home/tester && chmod 700 $S/run
    exit;;
  start)
    pkill -u tester kwin_wayland; pkill -u tester heptane; pkill -u tester dbus; pkill -u tester -f libexec; pgrep Xvfb >/dev/null || (setsid Xvfb :99 -screen 0 ${W:-1600}x${H:-900}x24 -nolisten tcp >/dev/null 2>&1 &); sleep .5
    exec setsid runuser -u tester -- bash /src/desktop/tools/stage.sh session </dev/null >$S/log 2>&1 &
    sleep ${2:-4}; exit;;
  do) [ $(id -u) = 0 ] && exec runuser -u tester -- bash /src/desktop/tools/stage.sh "$@";;
  stop) pkill -u tester kwin_wayland; pkill -u tester heptane; pkill -u tester dbus; exit;;
esac
export HOME=/home/tester XDG_RUNTIME_DIR=$S/run XDG_CURRENT_DESKTOP=Heptane:KDE QT_NO_XDG_DESKTOP_PORTAL=1 XDG_SESSION_TYPE=wayland LANG=en_US.UTF-8  QT_QPA_PLATFORMTHEME=heptane KDE_FULL_SESSION=true KDE_SESSION_VERSION=6 XDG_MENU_PREFIX=heptane-
export KWIN_COMPOSE=Q QT_FORCE_STDERR_LOGGING=1 KWIN_SCREENSHOT_NO_PERMISSION_CHECKS=1 KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 HEPTANE_STAGE=1
case $1 in
  session)
    cd ~
    exec dbus-run-session -- bash -c 'echo "$DBUS_SESSION_BUS_ADDRESS" > /build/stage/bus; exec kwin_wayland --x11-display :99 --width '${W:-1600}' --height '${H:-900}' --scale '${K:-1}' --xwayland --no-lockscreen --socket wayland-7 --exit-with-session /usr/bin/heptane-shell';;
  do) shift
    export QT_QPA_PLATFORM=wayland
    export DBUS_SESSION_BUS_ADDRESS=$(cat $S/bus) WAYLAND_DISPLAY=wayland-7
    exec "$@";;
esac

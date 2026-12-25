#!/usr/bin/env python3
"""The settings GTK reads from Heptane, and their types.

check-gtk.py source    check the source, as part of the build
check-gtk.py           check a running Heptane session: run it in Terminal
"""
import pathlib, re, sys

I = 'org.gnome.desktop.interface'
NEED = {(I, k): t for k, t in {
    'gtk-theme': 's', 'icon-theme': 's', 'cursor-theme': 's', 'cursor-size': 'i', 'font-name': 's', 'text-scaling-factor': 'd',
    'font-antialiasing': 's', 'font-hinting': 's', 'font-rgba-order': 's', 'font-rendering': 's',
    'enable-animations': 'b', 'overlay-scrolling': 'b', 'gtk-enable-primary-paste': 'b'}.items()}
NEED |= {('org.gnome.desktop.wm.preferences', 'button-layout'): 's', ('org.gnome.desktop.sound', 'event-sounds'): 'b', ('org.freedesktop.appearance', 'color-scheme'): 'u'}
bad = []

if sys.argv[1:] == ['source']:
    text = (pathlib.Path(__file__).parent / '../desktop/shell/portal.cpp').read_text()
    kind = lambda v: 's' if v.startswith('Q') else 'b' if v in ('true', 'false') else 'u' if v.endswith('u') else 'd' if '.' in v else 'i'
    have = {}
    for k, v in re.findall(r'\{QStringLiteral\("([\w-]+)"\), (?:dark \? )?(QStringLiteral|[\w.]+)', text): have.setdefault(k, set()).add(kind(v))
    bad = [f'{k}: need {t}, have {have.get(k)}' for (_, k), t in NEED.items() if t not in have.get(k, ())]
else:
    import gi
    gi.require_version('Gtk', '3.0'), gi.require_version('Gdk', '3.0')
    from gi.repository import Gdk, Gio, GLib, Gtk
    r = Gio.bus_get_sync(Gio.BusType.SESSION).call_sync('org.freedesktop.portal.Desktop', '/org/freedesktop/portal/desktop', 'org.freedesktop.portal.Settings', 'ReadAll',
                                                         GLib.Variant('(as)', (['org.gnome.*', 'org.freedesktop.appearance'],)), None, 0, 5000, None).get_child_value(0)
    for (g, k), t in NEED.items():
        v = r.lookup_value(g, None)
        v = None if v is None else v.lookup_value(k, None)
        if v is None or v.get_type_string() != t: bad.append(f'{g} {k}: need {t}, have {v}')
    dpi, res = Gtk.Settings.get_default().get_property('gtk-xft-dpi'), Gdk.Screen.get_default().get_resolution()
    print('GTK 3:', dpi, res)
    if dpi <= 0 or res <= 0: bad.append('GTK 3 has no text size')
if bad: sys.exit('GTK settings: ' + '; '.join(bad))
print('GTK settings: all', len(NEED), 'right')

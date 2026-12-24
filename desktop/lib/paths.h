#pragma once
#include <strings.h>
#include <string>
#include <string_view>

namespace paths {
using V = std::string_view;
struct Pair { V real, shown; };
inline constexpr Pair pairs[]{{"/home", "/Users"}, {"/opt", "/Program Files"}, {"/usr", "/Heptane"}, {"/opt", "/Program Files (x86)"}, {"/usr", "/Windows"}};

inline bool under(V p, V top) { return p.size() >= top.size() && !strncasecmp(p.data(), top.data(), top.size()) && (p.size() == top.size() || p[top.size()] == '/'); }

inline std::string shown(const std::string &p) {
    for (const auto &[real, name] : pairs) if (p.starts_with(real) && under(p, real)) return std::string(name) + p.substr(real.size());
    return p;
}

inline std::string real(const std::string &p) {
    for (const auto &[to, name] : pairs) if (under(p, name)) return std::string(to) + p.substr(name.size());
    return p;
}

inline bool quiet(V p) {
    static constexpr V l[]{"bin", "boot", "cdrom", "dev", "etc", "lib", "lib32", "lib64", "libx32", "lost+found", "media", "mnt", "proc", "root", "run", "sbin", "snap", "srv", "sys", "tmp", "var", "swapfile", "swap.img", "bin.usr-is-merged", "lib.usr-is-merged", "sbin.usr-is-merged"};
    if (p.size() < 2 || p[0] != '/') return false;
    for (const V x : l) if (p.substr(1) == x) return true;
    return false;
}

inline bool vital(V p) {
    if (p.starts_with("/usr/local/") && p.size() > 11) return false;
    if (p == "/" || p == "/home" || p == "/opt" || quiet(p) || under(p, "/usr")) return true;
    for (const V x : {"/boot", "/dev", "/proc", "/run", "/sys", "/var/lib"}) if (under(p, x)) return true;
    return false;
}
}

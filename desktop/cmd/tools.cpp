#include "base.h"
#include <arpa/inet.h>
#include <grp.h>
#include <ifaddrs.h>
#include <iostream>
#include <net/if.h>
#include <netdb.h>
#include <netpacket/packet.h>
#include <pwd.h>
#include <sys/statvfs.h>
#include <sys/sysinfo.h>
#include <sys/utsname.h>

static S read(const S &f) { std::ifstream in(f); std::stringstream b; b << in.rdbuf(); return b.str(); }
static S one(const S &f) { return trim(read(f)); }
static bool file(const S &p) { struct stat st; return !stat(p.c_str(), &st); }
static bool folder(const S &p) { struct stat st; return !stat(p.c_str(), &st) && S_ISDIR(st.st_mode); }
static int lost() { return fail("The system cannot find the file specified."); }
static int wrong() { return fail("The syntax of the command is incorrect."); }
static S whole(const S &p) { std::error_code e; S r = fs::absolute(p, e).lexically_normal().string(); while (r.size() > 1 && r.ends_with('/')) r.pop_back(); return r; }

struct Item { S name; struct stat st{}; bool dir = false, link = false; S to; };

static std::vector<Item> scan(const S &d, const S &mask, const S &kinds = {}, bool all = false) {
    std::vector<Item> l;
    DIR *h = opendir(d.empty() ? "." : d.c_str());
    if (!h) return l;
    const bool top = rooted(d);
    while (const auto *e = readdir(h)) {
        const S raw = e->d_name;
        const bool dot = raw == "." || raw == "..", hidden = !dot && (raw[0] == '.' || (top && paths::quiet("/" + raw)));
        if (top && dot) continue;
        Item i{top ? label(raw) : raw};
        if (!like(mask, i.name)) continue;
        const S p = (d.empty() ? S(".") : d) + "/" + raw;
        if (lstat(p.c_str(), &i.st)) continue;
        if (S_ISLNK(i.st.st_mode)) { i.link = true; char b[4096]; const auto n = readlink(p.c_str(), b, sizeof b); i.to.assign(b, n > 0 ? std::size_t(n) : 0); struct stat t; if (!stat(p.c_str(), &t)) i.st = t; }
        i.dir = S_ISDIR(i.st.st_mode);
        if (hidden && !all && kinds.find('h') == S::npos) continue;
        bool ok = true, no = false;
        for (char c : kinds) {
            if (c == '-') { no = true; continue; }
            const bool is = c == 'd' ? i.dir : c == 'h' ? hidden : c == 'r' ? !(i.st.st_mode & 0200) : c == 'l' ? i.link : !no;
            ok = ok && is != no, no = false;
        }
        if (ok) l.push_back(std::move(i));
    }
    closedir(h);
    std::ranges::sort(l, [](const Item &a, const Item &b) { return lower(a.name) < lower(b.name); });
    return l;
}

static std::pair<S, S> aim(const S &arg) {
    const S p = swap(bare(arg), '\\', '/');
    const auto cut = p.find_last_of("/:");
    const S last = cut == S::npos ? p : p.substr(cut + 1);
    if (last.find_first_of("*?") == S::npos) return {real(arg), {}};
    const S d = cut == S::npos ? S(".") : p.substr(0, cut + 1);
    return {real(d.size() > 1 && d != "./" ? d : d == "/" ? S("/") : S(".")), last};
}

static V sweep(const S &arg, bool dirs = false) {
    const auto [d, m] = aim(arg);
    if (m.empty()) return file(d) || !access(d.c_str(), F_OK) || fs::is_symlink(d) ? V{d} : V{};
    V l;
    for (const auto &i : scan(d, m)) if (i.name != "." && i.name != ".." && i.dir == dirs) l.push_back(real(d == "." ? i.name : (d == "/" ? S() : d) + "/" + i.name));
    return l;
}

static bool more(int &n, bool page) {
    if (stopped) return false;
    winsize w;
    if (!page || ++n < (ioctl(1, TIOCGWINSZ, &w) || !w.ws_row ? 25 : w.ws_row) - 1) return true;
    n = 0, put("Press any key to continue . . . "), std::fflush(stdout), cook(true);
    char c;
    const bool ok = ::read(0, &c, 1) == 1 && c != 3;
    cook(false), put("\n");
    return ok;
}

static int dir(const S &tail) {
    Args a = args(tail);
    if (a.rest.empty()) a.rest = {"."};
    const bool wide = a.has("w") || a.has("d"), plain = a.has("b"), deep = a.has("s"), page = a.has("p");
    S kinds = lower(a.value("a")), order = lower(a.value("o"));
    for (const auto &f : a.flags) { if (f.size() > 1 && std::tolower(f[0]) == 'a' && f[1] != ':') kinds = lower(f.substr(1)); if (f.size() > 1 && std::tolower(f[0]) == 'o' && f[1] != ':') order = lower(f.substr(1)); }
    const bool all = a.has("a") || !kinds.empty();
    if (a.has("o") && order.empty()) order = "gn";
    int n = 0;
    code = 0;
    for (const auto &w : a.rest) {
        auto [d, m] = aim(w);
        if (m.empty() && !folder(d)) { if (!deep && !file(d)) { if (!plain) say(" Volume in drive C has no label.\n\n Directory of {}\n\n", shown(whole(fs::path(d).parent_path().empty() ? "." : fs::path(d).parent_path().string()))); fail("File Not Found"); continue; } m = fs::path(d).filename().string(), d = fs::path(d).has_parent_path() ? fs::path(d).parent_path().string() : "."; }
        if (m.empty()) m = "*";
        const S top = whole(d);
        struct statvfs v{};
        statvfs(d.c_str(), &v);
        if (!plain) say(" Volume in drive {} has no label.\n Volume Serial Number is {:04X}-{:04X}\n", shown(top)[0], v.f_fsid >> 16 & 0xffff, v.f_fsid & 0xffff), n += 2;
        std::uintmax_t files = 0, dirs = 0, bytes = 0;
        bool any = false;
        const std::function<bool(const S &)> walk = [&](const S &at) {
            auto l = scan(at, m, kinds, all);
            if (!order.empty()) {
                bool back = false;
                for (auto c = order.rbegin(); c != order.rend(); ++c) {
                    if (*c == '-') continue;
                    back = std::next(c) != order.rend() && *std::next(c) == '-';
                    const char k = *c;
                    std::ranges::stable_sort(l, [&](const Item &x, const Item &y) {
                        const Item &p = back ? y : x, &q = back ? x : y;
                        return k == 's' ? p.st.st_size < q.st.st_size : k == 'd' ? p.st.st_mtime < q.st.st_mtime : k == 'g' ? p.dir > q.dir : k == 'e' ? lower(fs::path(p.name).extension()) < lower(fs::path(q.name).extension()) : lower(p.name) < lower(q.name);
                    });
                }
            }
            if (plain) { for (const auto &i : l) if (i.name != "." && i.name != "..") { any = true; say("{}\n", deep ? shown((at == "/" ? S() : at) + "/" + i.name) : i.name); if (!more(n, page)) return false; } }
            else if (!l.empty() && !(deep && std::ranges::all_of(l, [](const Item &i) { return i.name == "." || i.name == ".."; }) && m != "*")) {
                any = true;
                say("\n Directory of {}\n\n", shown(at)), n += 3;
                std::uintmax_t f = 0, k = 0, b = 0;
                std::size_t longest = 0, col = 0;
                if (wide) for (const auto &i : l) longest = std::max(longest, i.name.size() + 2u * i.dir);
                const std::size_t across = wide ? std::max<std::size_t>(1, std::size_t(columns()) / (longest + 2)) : 1;
                for (const auto &i : l) {
                    i.dir ? ++k : (++f, b += std::uintmax_t(i.st.st_size));
                    if (wide) { const S t = i.dir ? "[" + i.name + "]" : i.name; if (++col % across) say("{:<{}}", t, longest + 2); else say("{}\n", t); if (col % across == 0 && !more(n, page)) return false; continue; }
                    const S t = i.link ? i.name + " [" + shown(whole(i.to[0] == '/' ? i.to : at + "/" + i.to)) + "]" : i.name;
                    if (i.dir) say("{}    {:<15}{}\n", when(i.st.st_mtime), i.link ? "<SYMLINKD>" : "<DIR>", t); else say("{}{:>18} {}\n", when(i.st.st_mtime), i.link ? "<SYMLINK>        " : commas(std::uintmax_t(i.st.st_size)), t);
                    if (!more(n, page)) return false;
                }
                if (wide && col % across) put("\n");
                say("{:>16} File(s) {:>14} bytes\n", f, commas(b));
                if (!deep) say("{:>16} Dir(s)  {:>14} bytes free\n", k, commas(std::uintmax_t(v.f_bavail) * v.f_frsize));
                files += f, dirs += k, bytes += b, n += 2;
            }
            if (deep) for (const auto &i : scan(at, "*", "d", all)) if (i.name != "." && i.name != ".." && !i.link && !walk(real((at == "/" ? S() : at) + "/" + i.name))) return false;
            return true;
        };
        if (!walk(top)) return code;
        if (!any) fail("File Not Found");
        else if (deep && !plain) say("\n     Total Files Listed:\n{:>16} File(s) {:>14} bytes\n{:>16} Dir(s)  {:>14} bytes free\n", files, commas(bytes), dirs, commas(std::uintmax_t(v.f_bavail) * v.f_frsize));
    }
    return code;
}

static S landing(const S &from, const S &to, const S &mask) {
    const S name = fs::path(from).filename().string();
    if (folder(to)) return to + "/" + name;
    if (to.find_first_of("*?") == S::npos) return to;
    const fs::path t(to);
    const S pat = t.filename().string(), stem = fs::path(name).stem().string(), ext = fs::path(name).extension().string();
    const auto fill = [](const S &p, const S &v) { S r; for (std::size_t i = 0; i < p.size(); ++i) { if (p[i] == '*') { r += v.size() > i ? v.substr(i) : S(); break; } r += p[i] == '?' ? (i < v.size() ? S(1, v[i]) : S()) : S(1, p[i]); } return r; };
    const auto dot = pat.rfind('.');
    S r = fill(pat.substr(0, dot), stem);
    if (dot != S::npos) { const S e = fill(pat.substr(dot + 1), ext.empty() ? S() : ext.substr(1)); if (!e.empty()) r += "." + e; }
    return (t.parent_path().empty() ? S() : t.parent_path().string() + "/") + r;
}

static bool may(const S &to, bool yes, bool &all, const char *verb = "Overwrite") {
    if (yes || all || !file(to) || !isatty(0)) return true;
    return sure(std::format("{} {}? (Yes/No/All): ", verb, shown(whole(to))), &all);
}

static int copy(const S &tail) {
    const Args a = args(tail);
    V sets{{}};
    bool plus = false;
    for (S w : a.rest) {
        for (std::size_t p; !w.empty() && w[0] != '"' && (p = w.find('+')) != S::npos && !file(real(w));) { if (p) { if (plus) sets.back() += "\n" + w.substr(0, p); else sets.back().empty() ? void(sets.back() = w.substr(0, p)) : sets.push_back(w.substr(0, p)); } plus = true, w = w.substr(p + 1); }
        if (w.empty()) continue;
        if (plus) sets.back() += "\n" + w, plus = false; else if (sets.back().empty()) sets.back() = w; else sets.push_back(w);
    }
    if (sets[0].empty() || sets.size() > 2) return wrong();
    const V parts = split(sets[0], '\n');
    S to = sets.size() > 1 ? real(sets[1]) : ".";
    if (parts.size() > 1) {
        if (sets.size() < 2) to = real(parts[0]);
        S all;
        bool any = false;
        for (const auto &p : parts) for (const auto &f : sweep(p)) say("{}\n", f), all += read(f), any = true;
        if (!any) return lost();
        std::ofstream(to, std::ios::binary) << all;
        put("        1 file(s) copied.\n");
        return code = 0;
    }
    auto [d, m] = aim(parts[0]);
    if (m.empty() && folder(d)) m = "*";
    V l;
    if (m.empty()) l = sweep(parts[0]); else for (const auto &i : scan(d, m)) if (!i.dir) l.push_back(d == "." ? i.name : d + "/" + i.name);
    if (l.empty()) return lost();
    if (to.size() > 1 && bare(sets.size() > 1 ? sets[1] : "").ends_with('\\') && !folder(to)) return fail("The system cannot find the path specified.\n        0 file(s) copied.");
    int n = 0;
    bool all = false;
    code = 0;
    std::ofstream join;
    for (const auto &f : l) {
        if (stopped) break;
        const S t = landing(f, to, m);
        if (!m.empty()) say("{}\n", swap(f, '/', '\\'));
        std::error_code e;
        if (fs::equivalent(f, t, e)) { fail("The file cannot be copied onto itself."); continue; }
        if (!may(t, a.has("y"), all)) continue;
        fs::copy_file(f, t, fs::copy_options::overwrite_existing, e);
        e ? void(fail(e == std::errc::permission_denied ? "Access is denied." : e == std::errc::no_space_on_device ? "There is not enough space on the disk." : "The system cannot find the path specified.")) : void(++n);
    }
    say("{:>9} file(s) copied.\n", n);
    return code;
}

static int move(const S &tail) {
    const Args a = args(tail);
    if (a.rest.empty() || a.rest.size() > 2) return wrong();
    V l = sweep(a.rest[0]);
    if (l.empty()) return lost();
    const S to = a.rest.size() > 1 ? real(a.rest[1]) : ".";
    int n = 0;
    bool all = false, dirs = false;
    code = 0;
    for (const auto &f : l) {
        const S t = landing(f, to, {});
        if (!may(t, a.has("y"), all)) continue;
        if (l.size() > 1) say("{}\n", shown(whole(f)));
        dirs = folder(f);
        std::error_code e;
        fs::rename(f, t, e);
        if (e == std::errc::cross_device_link) { e.clear(), fs::copy(f, t, fs::copy_options::recursive | fs::copy_options::overwrite_existing | fs::copy_options::copy_symlinks, e); if (!e) fs::remove_all(f, e); }
        e ? void(fail(e == std::errc::permission_denied ? "Access is denied." : "The system cannot find the path specified.")) : void(++n);
    }
    say("{:>9} {} moved.\n", n, dirs ? "dir(s)" : "file(s)");
    return code;
}

static int del(const S &tail) {
    const Args a = args(tail);
    if (a.rest.empty()) return wrong();
    code = 0;
    for (const auto &w : a.rest) {
        auto [d, m] = aim(w);
        if (m.empty() && folder(d)) m = "*";
        if ((m == "*" || m == "*.*") && !a.has("q") && !sure(std::format("{}\\*, Are you sure (Y/N)? ", shown(whole(d))))) continue;
        bool any = false;
        const std::function<void(const S &, const S &)> clear = [&](const S &at, const S &mask) {
            for (const auto &i : scan(at, mask)) {
                if (i.dir && !i.link) continue;
                const S p = (at == "." ? S() : at + "/") + i.name;
                if (a.has("p") && !sure(std::format("{}, Delete (Y/N)? ", shown(whole(p))))) continue;
                any = true;
                if (!(i.st.st_mode & 0200) && !a.has("f") && !i.link) { say("{}\n", shown(whole(p))), fail("Access is denied."); continue; }
                if (unlink(p.c_str())) say("{}\n", shown(whole(p))), fail("Access is denied."); else if (a.has("s")) say("Deleted file - {}\n", shown(whole(p)));
            }
            if (a.has("s")) for (const auto &i : scan(at, "*", "d")) if (i.name != "." && i.name != ".." && !i.link) clear((at == "/" ? S() : at) + "/" + i.name, mask);
        };
        const fs::path p(d);
        if (m.empty()) clear(p.has_parent_path() ? p.parent_path().string() : ".", p.filename().string()); else clear(d, m);
        if (!any) say("Could Not Find {}\n", shown(whole(m.empty() ? d : d + "/" + m)));
    }
    return code;
}

static int ren(const S &tail) {
    const Args a = args(tail);
    if (a.rest.size() != 2 || a.rest[1].find_first_of("\\/") != S::npos) return wrong();
    V l = sweep(a.rest[0]);
    if (l.empty()) l = sweep(a.rest[0], true);
    if (l.empty()) return lost();
    code = 0;
    for (const auto &f : l) {
        const S d = fs::path(f).has_parent_path() ? fs::path(f).parent_path().string() + "/" : S(), t = landing(f, d + bare(a.rest[1]), {}), to = folder(d + bare(a.rest[1])) && !same(bare(a.rest[1]), fs::path(f).filename().string()) ? d + bare(a.rest[1]) : t;
        if (file(to) && !same(to, f)) { fail("A duplicate file name exists, or the file\ncannot be found."); continue; }
        if (std::rename(f.c_str(), to.c_str())) fail("Access is denied.");
    }
    return code;
}

static int md(const S &tail) {
    const Args a = args(tail);
    if (a.rest.empty()) return wrong();
    code = 0;
    for (const auto &w : a.rest) {
        std::error_code e;
        const S p = real(w);
        if (file(p)) { fail("A subdirectory or file " + bare(w) + " already exists."); continue; }
        fs::create_directories(p, e);
        if (e) fail("Access is denied.");
    }
    return code;
}

static int rd(const S &tail) {
    const Args a = args(tail);
    if (a.rest.empty()) return wrong();
    code = 0;
    for (const auto &w : a.rest) {
        const S p = real(w);
        std::error_code e;
        if (!folder(p)) { file(p) ? fail("The directory name is invalid.") : lost(); continue; }
        if (whole(p) == home() || paths::vital(whole(p))) { fail("Access is denied."); continue; }
        if (!a.has("s")) { if (rmdir(p.c_str())) fail(errno == ENOTEMPTY || errno == EEXIST ? "The directory is not empty." : "Access is denied."); continue; }
        if (!a.has("q") && !sure(std::format("{}, Are you sure (Y/N)? ", bare(w)))) continue;
        fs::remove_all(p, e);
        if (e) fail("Access is denied.");
    }
    return code;
}

static int type(const S &tail) {
    const Args a = args(tail);
    if (a.rest.empty()) return wrong();
    V l;
    code = 0;
    for (const auto &w : a.rest) { const V f = sweep(w); if (f.empty()) lost(); l.insert(l.end(), f.begin(), f.end()); }
    for (const auto &f : l) {
        if (folder(f)) { fail("Access is denied."); continue; }
        if (l.size() > 1) say("\n{}\n\n\n", f);
        std::ifstream in(f, std::ios::binary);
        if (!in) { fail("Access is denied."); continue; }
        char b[65536];
        while (in.read(b, sizeof b), in.gcount() > 0 && !stopped) put({b, std::size_t(in.gcount())});
    }
    return code;
}

static int cls(const S &) { put("\033[H\033[2J\033[3J"); return code = 0; }
static int pause(const S &) { put("Press any key to continue . . . "), std::fflush(stdout), cook(true); char c; if (::read(0, &c, 1) == 1 && c == 3) stopped = 1; cook(false), put("\n"); return code = 0; }
static int ver(const S &) { put("\nHeptane [Version " HEPTANE_VERSION "]\n"); return code = 0; }
static int vol(const S &t) { const S p = trim(t).empty() ? S(".") : real(trim(t) + "\\"); struct statvfs v{}; if (statvfs(p.c_str(), &v)) return fail("The system cannot find the path specified."); say(" Volume in drive {} has no label.\n Volume Serial Number is {:04X}-{:04X}\n", shown(whole(p))[0], v.f_fsid >> 16 & 0xffff, v.f_fsid & 0xffff); return code = 0; }

static int clock(const S &tail, bool date) {
    const S t = trim(tail);
    if (same(t, "/t")) { say("{}\n", date ? var("DATE") : when(time(nullptr), false, true)); return code = 0; }
    S to = t;
    if (to.empty()) { say("The current {} is: {}\n", date ? "date" : "time", var(date ? "DATE" : "TIME")); to = trim(line(date ? "Enter the new date: (mm-dd-yy) " : "Enter the new time: ")); if (to.empty()) return code = 0; }
    int a = 0, b = 0, c = 0;
    if (date ? std::sscanf(to.c_str(), "%d%*[-/.]%d%*[-/.]%d", &a, &b, &c) != 3 : std::sscanf(to.c_str(), "%d:%d:%d", &a, &b, &c) < 2) return fail(date ? "The system cannot accept the date entered." : "The system cannot accept the time entered.");
    return spawn({"timedatectl", "set-time", date ? std::format("{:04}-{:02}-{:02}", c < 100 ? 2000 + c : c, a, b) : std::format("{:02}:{:02}:{:02}", a, b, c)});
}
static int date(const S &t) { return clock(t, true); }
static int hour(const S &t) { return clock(t, false); }

static int start(const S &tail) {
    V w;
    bool named = false;
    for (const auto &x : words(tail)) { if (x[0] == '/' && access(x.c_str(), F_OK)) continue; if (w.empty() && !named && x[0] == '"' && tail.find(x) == tail.find_first_not_of(" ")) { named = true; continue; } w.push_back(x); }
    if (w.empty()) return spawn({"heptane-cmd"}, false);
    const S first = bare(w[0]), at = real(first);
    if (first.find("://") != S::npos || file(at)) if (!(file(at) && !folder(at) && !access(at.c_str(), X_OK))) return spawn({"gdbus", "call", "--session", "--dest", "org.heptane.Shell", "--object-path", "/Shell", "--method", folder(at) ? "org.heptane.Shell.Explore" : "org.heptane.Shell.Open", file(at) ? whole(at) : first}, false);
    S t = "/usr/lib/heptane/cmd /c";
    for (const auto &x : w) t += " " + x;
    if (!found(first).empty() || !found(lower(first)).empty() || fs::path(first).extension() == ".bat") return spawn({"heptane-cmd", "/k", [&] { S r; for (const auto &x : w) r += (r.empty() ? "" : " ") + x; return r; }()}, false);
    V a{"/usr/lib/heptane/cmd", "/c"};
    a.insert(a.end(), w.begin(), w.end());
    return spawn(a);
}
static int explorer(const S &tail) { const S t = trim(tail); spawn({"gdbus", "call", "--session", "--dest", "org.heptane.Shell", "--object-path", "/Shell", "--method", "org.heptane.Shell.Explore", t.empty() ? S() : whole(real(t))}, false); return code = 0; }
static int applet(const S &tail) { S t = trim(tail); if (t.starts_with(' ')) t = t.substr(1); return spawn({"gdbus", "call", "--session", "--dest", "org.heptane.Shell", "--object-path", "/Shell", "--method", "org.heptane.Shell.Control", t}, false); }

static int color(const S &tail) {
    const S t = lower(trim(tail));
    if (t.size() > 2 || t.find_first_not_of("0123456789abcdef") != S::npos || (t.size() == 2 && t[0] == t[1])) return code = 1;
    ask("color", t.size() == 1 ? "0" + t : t);
    return code = 0;
}

static int mode(const S &tail) {
    const S t = lower(tail);
    int c = 0, l = 0;
    if (const auto i = t.find("cols="); i != S::npos) c = std::atoi(t.c_str() + i + 5);
    if (const auto i = t.find("lines="); i != S::npos) l = std::atoi(t.c_str() + i + 6);
    if (!c && !l) if (std::sscanf(t.c_str(), "%*[^0-9]%d,%d", &c, &l) < 1) c = l = 0;
    winsize w{};
    ioctl(1, TIOCGWINSZ, &w);
    if (c || l) ask("size", std::format("{} {}", c ? c : w.ws_col, l ? l : w.ws_row));
    else say("\nStatus for device CON:\n----------------------\n    Lines:          300\n    Columns:        {}\n    Keyboard rate:  31\n    Keyboard delay: 1\n    Code page:      65001\n\n", w.ws_col);
    return code = 0;
}

static int clip(const S &) { S t; char b[4096]; for (ssize_t n; (n = ::read(0, b, sizeof b)) > 0;) t.append(b, std::size_t(n)); ask("clip", t); return code = 0; }

static S serial(const S &p) { struct statvfs v{}; statvfs(p.c_str(), &v); return std::format("{:04X}-{:04X}", v.f_fsid >> 16 & 0xffff, v.f_fsid & 0xffff); }

static int tree(const S &tail) {
    const Args a = args(tail);
    const S top = whole(a.rest.empty() ? "." : real(a.rest[0]));
    if (!folder(top)) return fail("Invalid path - " + shown(top));
    say("Folder PATH listing\nVolume serial number is {}\n{}\n", serial(top), a.rest.empty() ? "C:." : shown(top));
    bool any = false;
    const std::function<void(const S &, const S &)> walk = [&](const S &at, const S &lead) {
        const auto l = scan(at, "*");
        V dirs, files;
        for (const auto &i : l) if (i.name != "." && i.name != "..") (i.dir ? dirs : files).push_back(i.name);
        if (a.has("f")) { for (const auto &f : files) say("{}{}   {}\n", lead, dirs.empty() ? " " : a.has("a") ? "|" : "│", f); if (!files.empty()) say("{}{}\n", lead, dirs.empty() ? "" : a.has("a") ? "|" : "│"); }
        for (std::size_t i = 0; i < dirs.size() && !stopped; ++i) {
            any = true;
            const bool end = i + 1 == dirs.size();
            say("{}{}{}\n", lead, a.has("a") ? end ? "\\---" : "+---" : end ? "└───" : "├───", dirs[i]);
            if (!fs::is_symlink(at + "/" + dirs[i])) walk(at + "/" + dirs[i], lead + (end ? "    " : a.has("a") ? "|   " : "│   "));
        }
    };
    walk(top, {});
    if (!any) put("No subfolders exist\n\n");
    return code = 0;
}

static int attrib(const S &tail) {
    V sets, paths;
    bool deep = false;
    for (const auto &w : words(tail)) { if ((w[0] == '+' || w[0] == '-') && w.size() == 2) sets.push_back(lower(w)); else if (same(w, "/s")) deep = true; else if (w[0] != '/') paths.push_back(w); }
    if (paths.empty()) paths = {"*"};
    code = 0;
    for (const auto &w : paths) {
        auto [d, m] = aim(w);
        if (m.empty()) { if (!file(d)) { say("File not found - {}\n", bare(w)); continue; } m = fs::path(d).filename().string(), d = fs::path(d).has_parent_path() ? fs::path(d).parent_path().string() : "."; }
        const std::function<void(const S &)> walk = [&](const S &at) {
            for (const auto &i : scan(at, m, {}, true)) {
                if (i.name == "." || i.name == ".." || (i.dir && m.find_first_of("*?") != S::npos)) continue;
                const S p = (at == "." ? S() : at + "/") + i.name;
                if (sets.empty()) { say("A   {}{}{}     {}\n", ' ', i.name[0] == '.' ? 'H' : ' ', i.st.st_mode & 0200 ? ' ' : 'R', shown(whole(p))); continue; }
                for (const auto &s : sets) {
                    if (s[1] == 'r') { if (chmod(p.c_str(), s[0] == '+' ? i.st.st_mode & ~0222u : i.st.st_mode | 0200u)) fail("Access denied - " + shown(whole(p))); }
                    else if (s[1] == 'h' && (i.name[0] == '.') != (s[0] == '+')) std::rename(p.c_str(), ((at == "." ? S() : at + "/") + (s[0] == '+' ? "." + i.name : i.name.substr(1))).c_str());
                }
            }
            if (deep) for (const auto &i : scan(at, "*", "d")) if (i.name != "." && i.name != ".." && !i.link) walk(at + "/" + i.name);
        };
        walk(d);
    }
    return code;
}

static int xcopy(const S &tail) {
    const Args a = args(tail);
    if (a.rest.empty()) return fail("Invalid number of parameters\n0 File(s) copied", 4);
    auto [d, m] = aim(a.rest[0]);
    if (m.empty() && !folder(d)) { if (!file(d)) return fail("File not found - " + fs::path(d).filename().string() + "\n0 File(s) copied", 4); m = fs::path(d).filename().string(), d = fs::path(d).has_parent_path() ? fs::path(d).parent_path().string() : "."; }
    if (m.empty()) m = "*";
    const S to = a.rest.size() > 1 ? real(a.rest[1]) : ".";
    int n = 0;
    bool all = false;
    if (!file(to) && a.rest.size() > 1 && !a.has("i") && !bare(a.rest[1]).ends_with('\\')) { const S r = lower(trim(line(std::format("Does {} specify a file name\nor directory name on the target\n(F = file, D = directory)? ", shown(whole(to)))))); if (!r.starts_with('d')) { std::error_code e; fs::copy_file(d + "/" + m, to, e); say("{}\n1 File(s) copied\n", d + "/" + m); return code = 0; } }
    code = 0;
    const std::function<void(const S &, const S &)> walk = [&](const S &from, const S &dst) {
        std::error_code e;
        const auto l = scan(from, m, {}, a.has("h"));
        if (!l.empty() || a.has("e")) fs::create_directories(dst, e);
        if (e) { fail("Unable to create directory - " + shown(whole(dst)), 4); return; }
        for (const auto &i : l) {
            if (i.dir || stopped) continue;
            if (!may(dst + "/" + i.name, a.has("y"), all)) continue;
            if (!a.has("q")) say("{}\n", swap((from == "." ? S() : from + "/") + i.name, '/', '\\'));
            fs::copy_file(from + "/" + i.name, dst + "/" + i.name, fs::copy_options::overwrite_existing, e);
            e ? void(fail("Access denied", 4)) : void(++n);
        }
        if (a.has("s") || a.has("e")) for (const auto &i : scan(from, "*", "d", a.has("h"))) if (i.name != "." && i.name != ".." && !i.link && whole(from + "/" + i.name) != whole(to)) walk(from + "/" + i.name, dst + "/" + i.name);
    };
    walk(d, to);
    say("{} File(s) copied\n", n);
    return code;
}

static int mklink(const S &tail) {
    const Args a = args(tail);
    if (a.rest.size() != 2) return wrong();
    const S l = real(a.rest[0]), t = real(a.rest[1]);
    if (a.has("h") ? link(t.c_str(), l.c_str()) : symlink(t.c_str(), l.c_str())) return fail(errno == EEXIST ? "Cannot create a file when that file already exists." : "Access is denied.");
    say("{} created for {} <<{}>> {}\n", a.has("h") ? "Hardlink" : a.has("j") ? "Junction" : "symbolic link", bare(a.rest[0]), a.has("h") || a.has("j") ? "===" : "===", bare(a.rest[1]));
    return code = 0;
}

static int find(const S &tail) {
    const Args a = args(tail);
    if (a.rest.empty() || a.rest[0][0] != '"') return fail("FIND: Parameter format not correct", 2);
    const S want = a.has("i") ? lower(bare(a.rest[0])) : bare(a.rest[0]);
    V l;
    code = 1;
    for (std::size_t i = 1; i < a.rest.size(); ++i) { const V f = sweep(a.rest[i]); if (f.empty()) say("File not found - {}\n", upper(bare(a.rest[i]))); l.insert(l.end(), f.begin(), f.end()); }
    const auto pass = [&](std::istream &in, const S &name) {
        int n = 0, hits = 0;
        if (!name.empty() && !a.has("c")) say("\n---------- {}\n", upper(name));
        for (S t; std::getline(in, t) && !stopped;) { ++n; if (((a.has("i") ? lower(t) : t).find(want) != S::npos) == a.has("v")) continue; ++hits, code = 0; if (!a.has("c")) say("{}{}\n", a.has("n") ? std::format("[{}]", n) : S(), t); }
        if (a.has("c")) name.empty() ? say("{}\n", hits) : say("\n---------- {}: {}\n", upper(name), hits);
    };
    if (a.rest.size() == 1) pass(std::cin, {}); else for (const auto &f : l) { std::ifstream in(f); pass(in, f); }
    return code;
}

static int findstr(const S &tail) {
    V g{"grep"}, files;
    S pat;
    bool got = false, literal = false;
    for (const auto &w : words(tail)) {
        const S f = lower(w);
        if (w[0] == '/' && (w.size() < 3 || f[2] == ':')) {
            if (f.starts_with("/c:")) g.push_back("-e"), g.push_back(bare(w.substr(3))), got = true;
            else if (f == "/i") g.push_back("-i"); else if (f == "/n") g.push_back("-n"); else if (f == "/v") g.push_back("-v"); else if (f == "/s") g.push_back("-r"); else if (f == "/m") g.push_back("-l"); else if (f == "/x") g.push_back("-x"); else if (f == "/l") literal = true;
        } else if (!got) { for (const auto &p : split(bare(w), ' ')) if (!p.empty()) g.push_back("-e"), g.push_back(p); got = true; }
        else for (const auto &f_ : sweep(w)) files.push_back(f_);
    }
    if (!got) return fail("FINDSTR: Bad command line", 2);
    if (literal) g.push_back("-F");
    g.push_back("--"), g.insert(g.end(), files.begin(), files.end());
    return spawn(g);
}

static int sort(const S &tail) {
    const Args a = args(tail);
    V l;
    const auto pass = [&](std::istream &in) { for (S t; std::getline(in, t);) l.push_back(t); };
    if (a.rest.empty()) pass(std::cin); else { std::ifstream in(real(a.rest[0])); if (!in) return fail(shown(whole(real(a.rest[0]))) + "The system cannot find the file specified."); pass(in); }
    std::ranges::stable_sort(l, [&](const S &x, const S &y) { return a.has("r") ? lower(y) < lower(x) : lower(x) < lower(y); });
    for (const auto &x : l) say("{}\n", x);
    return code = 0;
}

static int fc(const S &tail) {
    const Args a = args(tail);
    if (a.rest.size() != 2) return fail("FC: Insufficient number of file specifications", 2);
    const S x = real(a.rest[0]), y = real(a.rest[1]);
    if (!file(x) || !file(y)) return fail(std::format("FC: cannot open {} - No such file or folder", upper(bare(a.rest[file(x)]))), 2);
    say("Comparing files {} and {}\n", bare(a.rest[0]), upper(bare(a.rest[1])));
    if (read(x) == read(y)) return put("FC: no differences encountered\n\n"), code = 0;
    return spawn({"diff", "--", x, y});
}

static int where(const S &tail) {
    const Args a = args(tail);
    code = 1;
    for (const auto &w : a.rest) {
        const S b = lower(bare(w)), n = b.ends_with(".exe") ? b.substr(0, b.size() - 4) : bare(w);
        for (const auto &d : split(std::getenv("PATH") ? std::getenv("PATH") : "", ':')) for (const auto &i : scan(d, n)) if (!i.dir && (i.st.st_mode & 0111)) say("{}\n", shown(d + "/" + i.name)), code = 0;
    }
    return code ? fail("INFO: Could not find files for the given pattern(s).") : 0;
}

static int timeout(const S &tail) {
    const Args a = args(tail);
    S v = a.value("t");
    if (v.empty() && !a.rest.empty()) v = a.rest[0];
    long n = std::atol(v.c_str());
    cook(true);
    while (n && !stopped) {
        say("\rWaiting for {} seconds, {} to continue ...", n, a.has("nobreak") ? "press CTRL+C to quit" : "press a key"), std::fflush(stdout);
        fd_set f;
        FD_ZERO(&f);
        FD_SET(0, &f);
        timeval t{1, 0};
        if (select(1, &f, nullptr, nullptr, &t) > 0) { char c; if (::read(0, &c, 1) != 1 || c == 3) stopped = c == 3; if (!a.has("nobreak") || c == 3) break; }
        if (n > 0) --n;
    }
    cook(false), put("\n");
    return code = 0;
}

static int choice(const S &tail) {
    const Args a = args(tail);
    S set = "YN", text;
    const V w = words(tail);
    for (std::size_t i = 0; i < w.size(); ++i) { if (same(w[i].substr(0, 2), "/c")) set = upper(w[i].size() > 3 ? w[i].substr(3) : i + 1 < w.size() ? w[++i] : set); else if (same(w[i].substr(0, 2), "/m")) text = bare(w[i].size() > 3 ? w[i].substr(3) : i + 1 < w.size() ? w[++i] : S()) + " "; }
    S list;
    for (char c : set) list += (list.empty() ? "" : ",") + S(1, c);
    put(text + "[" + list + "]?"), std::fflush(stdout), cook(true);
    char c = 0;
    std::size_t at = S::npos;
    while (::read(0, &c, 1) == 1 && c != 3 && (at = set.find(char(std::toupper(c)))) == S::npos) put("\a"), std::fflush(stdout);
    cook(false);
    if (c == 3) { stopped = 1; return code = 0; }
    say("{}\n", set[at]);
    return code = int(at) + 1;
}

static int whoami(const S &) { char h[256] = ""; gethostname(h, 255); say("{}\\{}\n", lower(h), lower(getpwuid(getuid())->pw_name)); return code = 0; }
static int hostname(const S &) { char h[256] = ""; gethostname(h, 255); say("{}\n", h); return code = 0; }

struct Net { S name, title; V v4, v6, masks; S mac, gate; bool up = false, wifi = false, loop = false; unsigned index = 0; };
static std::vector<Net> nets() {
    std::vector<Net> l;
    ifaddrs *a;
    if (getifaddrs(&a)) return l;
    int wired = 0, air = 0;
    for (auto *i = a; i; i = i->ifa_next) {
        auto n = std::ranges::find(l, S(i->ifa_name), &Net::name);
        if (n == l.end()) {
            Net x{i->ifa_name};
            x.wifi = folder("/sys/class/net/" + x.name + "/wireless"), x.loop = i->ifa_flags & IFF_LOOPBACK, x.up = i->ifa_flags & IFF_RUNNING, x.index = if_nametoindex(i->ifa_name);
            const int k = x.wifi ? ++air : x.loop ? 0 : ++wired;
            x.title = (x.wifi ? "Wireless LAN adapter Wireless Network Connection" : "Ethernet adapter Local Area Connection") + (k > 1 ? " " + std::to_string(k) : S());
            l.push_back(x), n = l.end() - 1;
        }
        if (!i->ifa_addr) continue;
        char b[INET6_ADDRSTRLEN];
        if (i->ifa_addr->sa_family == AF_INET) {
            n->v4.push_back(inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in *>(i->ifa_addr)->sin_addr, b, sizeof b));
            n->masks.push_back(inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in *>(i->ifa_netmask)->sin_addr, b, sizeof b));
        } else if (i->ifa_addr->sa_family == AF_INET6) n->v6.push_back(inet_ntop(AF_INET6, &reinterpret_cast<sockaddr_in6 *>(i->ifa_addr)->sin6_addr, b, sizeof b));
        else if (i->ifa_addr->sa_family == AF_PACKET) { const auto *p = reinterpret_cast<sockaddr_ll *>(i->ifa_addr); for (int k = 0; k < p->sll_halen; ++k) n->mac += std::format("{}{:02X}", k ? "-" : "", p->sll_addr[k]); }
    }
    freeifaddrs(a);
    std::ifstream in("/proc/net/route");
    for (S t; std::getline(in, t);) { std::stringstream s(t); S name, to, via; s >> name >> to >> via; if (to != "00000000") continue; for (auto &n : l) if (n.name == name) { in_addr g{unsigned(std::stoul(via, nullptr, 16))}; n.gate = inet_ntoa(g); } }
    return l;
}

static int ipconfig(const S &tail) {
    const Args a = args(tail);
    if (a.has("flushdns")) { take("resolvectl flush-caches"); put("\nIP Configuration\n\nSuccessfully flushed the DNS Resolver Cache.\n"); return code = 0; }
    const S act = "nmcli -t -f UUID connection show --active | while read -r u; do ";
    if (a.has("release")) take(act + "nmcli connection down $u; done"); else if (a.has("renew")) take(act + "nmcli connection up $u; done");
    const bool all = a.has("all");
    const auto field = [&](S k, const S &v) { while (k.size() < 34) k += k.size() % 2 ? ' ' : '.'; say("   {}: {}\n", k, v); };
    char h[256] = "";
    gethostname(h, 255);
    put("\nIP Configuration\n\n");
    S dns, suffix;
    if (all) {
        std::ifstream in(file("/run/systemd/resolve/resolv.conf") ? "/run/systemd/resolve/resolv.conf" : "/etc/resolv.conf");
        for (S t; std::getline(in, t);) { if (t.starts_with("nameserver ")) dns += (dns.empty() ? "" : "\n") + S(39, ' ') + t.substr(11); else if (t.starts_with("search ")) suffix = t.substr(7); }
        dns = trim(dns);
        field("Host Name", h), field("Primary Dns Suffix ", ""), field("Node Type", "Hybrid"), field("IP Routing Enabled", one("/proc/sys/net/ipv4/ip_forward") == "1" ? "Yes" : "No"), field("WINS Proxy Enabled", "No");
        if (!suffix.empty()) field("DNS Suffix Search List", suffix);
    }
    for (const auto &n : nets()) {
        if (n.loop) continue;
        say("\n{}:\n\n", n.title);
        if (!n.up) field("Media State", "Media disconnected");
        field("Connection-specific DNS Suffix ", suffix);
        if (all) {
            field("Description", n.name), field("Physical Address", n.mac);
            field("DHCP Enabled", take("nmcli -g ipv4.method connection show \"$(nmcli -g GENERAL.CONNECTION device show " + n.name + " 2> /dev/null)\" 2> /dev/null").starts_with("manual") ? "No" : "Yes"), field("Autoconfiguration Enabled", "Yes");
        }
        for (const auto &v : n.v6) field(v.starts_with("fe80") ? "Link-local IPv6 Address" : "IPv6 Address", v + (v.starts_with("fe80") ? "%" + std::to_string(n.index) : S()) + (all ? "(Preferred)" : ""));
        for (std::size_t i = 0; i < n.v4.size(); ++i) field("IPv4 Address", n.v4[i] + (all ? "(Preferred)" : "")), field("Subnet Mask", n.masks[i]);
        if (n.up) field("Default Gateway", n.gate);
        if (all && n.up) field("DNS Servers", dns);
    }
    return code = 0;
}

static S resolve(const S &host, int family, S *name = nullptr) {
    addrinfo hint{}, *r = nullptr;
    hint.ai_family = family, hint.ai_flags = AI_CANONNAME;
    if (getaddrinfo(host.c_str(), nullptr, &hint, &r) || !r) return {};
    char b[NI_MAXHOST] = "";
    getnameinfo(r->ai_addr, r->ai_addrlen, b, sizeof b, nullptr, 0, NI_NUMERICHOST);
    if (name) *name = r->ai_canonname ? r->ai_canonname : host;
    freeaddrinfo(r);
    return b;
}

static int ping(const S &tail) {
    int n = 4, size = 32, ttl = 0, wait = 4000, family = AF_UNSPEC;
    bool forever = false;
    S host;
    const V w = words(tail);
    const bool unix_ = std::ranges::any_of(w, [](const S &x) { return x == "-c" || x == "-I" || x == "-s" || x == "-W" || x == "-q" || x == "-f"; });
    if (unix_) return shell("ping " + trim(tail));
    for (std::size_t i = 0; i < w.size(); ++i) {
        const S f = lower(w[i]);
        const auto num = [&] { return i + 1 < w.size() ? std::atoi(w[++i].c_str()) : 0; };
        if (f[0] == '-' || f[0] == '/') { switch (f.size() > 1 ? f[1] : 0) { case 't': forever = true; break; case 'n': n = num(); break; case 'l': size = num(); break; case 'i': ttl = num(); break; case 'w': wait = num(); break; case '4': family = AF_INET; break; case '6': family = AF_INET6; break; default: break; } }
        else host = bare(w[i]);
    }
    if (host.empty()) return say("\n{}\n", help("ping")), code = 1;
    S full;
    const S ip = resolve(host, family == AF_UNSPEC && !resolve(host, AF_INET).empty() ? AF_INET : family, &full);
    if (ip.empty()) return fail("Ping request could not find host " + host + ". Please check the name and try again.");
    const S who = ip == host ? ip : full + " [" + ip + "]";
    say("\nPinging {} with {} bytes of data:\n", who, size);
    int sent = 0, got = 0;
    double low = 1e9, high = 0, sum = 0;
    while (!stopped && (forever || sent < n)) {
        if (sent) usleep(1000000);
        if (stopped) break;
        std::fflush(stdout), ++sent;
        const S r = take(std::format("ping -n -c 1 -s {} -W {} {} {} 2>&1", size, std::max(1, wait / 1000), ttl ? "-t " + std::to_string(ttl) : S(), ip));
        if (stopped && r.find("time=") == S::npos) { --sent; break; }
        if (const auto t = r.find("time="); t != S::npos) {
            const double ms = std::atof(r.c_str() + t + 5);
            const auto k = r.find("ttl=");
            const S time = ms < 1 ? S("time<1ms") : std::format("time={}ms", long(ms + .5));
            say("Reply from {}: bytes={} {} TTL={}\n", ip, size, time, k == S::npos ? 64 : std::atoi(r.c_str() + k + 4));
            ++got, low = std::min(low, ms), high = std::max(high, ms), sum += ms;
        } else if (const auto u = r.find("Unreachable"); u != S::npos) { const auto f = r.find("From "); say("Reply from {}: Destination host unreachable.\n", f == S::npos ? ip : r.substr(f + 5, r.find(' ', f + 5) - f - 5)); ++got; }
        else if (r.find("exceeded") != S::npos) { const auto f = r.find("From "); say("Reply from {}: TTL expired in transit.\n", r.substr(f + 5, r.find(' ', f + 5) - f - 5)); ++got; }
        else if (r.find("unreachable") != S::npos) put("PING: transmit failed. General failure.\n");
        else put("Request timed out.\n");
        std::fflush(stdout);
    }
    say("\nPing statistics for {}:\n    Packets: Sent = {}, Received = {}, Lost = {} ({}% loss),\n", ip, sent, got, sent - got, sent ? (sent - got) * 100 / sent : 0);
    if (high) say("Approximate round trip times in milli-seconds:\n    Minimum = {}ms, Maximum = {}ms, Average = {}ms\n", long(low), long(high + .5), long(sum / got + .5));
    if (stopped) put("Control-C\n^C\n"), stopped = 0;
    return code = got ? 0 : 1;
}

static int tracert(const S &tail) {
    S host;
    bool names = true;
    int hops = 30;
    const V w = words(tail);
    for (std::size_t i = 0; i < w.size(); ++i) { if (same(w[i], "-d")) names = false; else if (same(w[i], "-h") && i + 1 < w.size()) hops = std::atoi(w[++i].c_str()); else host = bare(w[i]); }
    if (host.empty()) return say("\n{}\n", help("tracert")), code = 1;
    S full;
    const S ip = resolve(host, AF_INET, &full);
    if (ip.empty()) return fail("Unable to resolve target system name " + host + ".");
    say("\nTracing route to {}\nover a maximum of {} hops:\n\n", ip == host ? ip : full + " [" + ip + "]", hops);
    for (int t = 1; t <= hops && !stopped; ++t) {
        say("{:>3} ", t), std::fflush(stdout);
        S at;
        for (int k = 0; k < 3 && !stopped; ++k) {
            const auto a = std::chrono::steady_clock::now();
            const S r = take(std::format("ping -n -c 1 -W 2 -t {} {} 2>&1", t, ip));
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - a).count();
            const auto f = r.find("From "), b = r.find("bytes from ");
            if (b != S::npos) at = ip; else if (f != S::npos) at = r.substr(f + 5, r.find(' ', f + 5) - f - 5);
            if (b == S::npos && f == S::npos) put("    *    "); else say("{:>5} ms ", ms < 1 ? S("<1") : std::to_string(long(b == S::npos ? ms : std::atof(r.c_str() + r.find("time=") + 5) + .5)));
            std::fflush(stdout);
        }
        char h[NI_MAXHOST] = "";
        if (names && !at.empty()) { sockaddr_in s{}; s.sin_family = AF_INET, inet_pton(AF_INET, at.c_str(), &s.sin_addr); if (getnameinfo(reinterpret_cast<sockaddr *>(&s), sizeof s, h, sizeof h, nullptr, 0, NI_NAMEREQD)) *h = 0; }
        say(" {}\n", at.empty() ? "Request timed out." : *h ? S(h) + " [" + at + "]" : at);
        if (at == ip) break;
    }
    if (!stopped) put("\nTrace complete.\n");
    return code = 0;
}

static int nslookup(const S &tail) {
    const V w = words(tail);
    if (w.empty()) return fail("Usage: nslookup host");
    std::ifstream in(file("/run/systemd/resolve/resolv.conf") ? "/run/systemd/resolve/resolv.conf" : "/etc/resolv.conf");
    S dns;
    for (S t; dns.empty() && std::getline(in, t);) if (t.starts_with("nameserver ")) dns = trim(t.substr(11));
    char h[NI_MAXHOST] = "";
    sockaddr_in s{};
    s.sin_family = AF_INET;
    if (inet_pton(AF_INET, dns.c_str(), &s.sin_addr) != 1 || getnameinfo(reinterpret_cast<sockaddr *>(&s), sizeof s, h, sizeof h, nullptr, 0, NI_NAMEREQD)) *h = 0;
    say("Server:  {}\nAddress:  {}\n\n", *h ? h : "UnKnown", dns);
    addrinfo hint{}, *r = nullptr;
    hint.ai_socktype = SOCK_STREAM, hint.ai_flags = AI_CANONNAME;
    if (getaddrinfo(w[0].c_str(), nullptr, &hint, &r)) return fail(std::format("*** {} can't find {}: Non-existent domain", *h ? h : "UnKnown", w[0]));
    V l;
    for (auto *i = r; i; i = i->ai_next) { char b[NI_MAXHOST]; getnameinfo(i->ai_addr, i->ai_addrlen, b, sizeof b, nullptr, 0, NI_NUMERICHOST), l.push_back(b); }
    say("Non-authoritative answer:\nName:    {}\n{} ", r->ai_canonname ? r->ai_canonname : w[0], l.size() > 1 ? "Addresses:" : "Address: ");
    for (std::size_t i = 0; i < l.size(); ++i) say("{}{}\n", i ? "          " : "", l[i]);
    put("\n"), freeaddrinfo(r);
    return code = 0;
}

static int getmac(const S &) { put("\nPhysical Address    Transport Name\n=================== ==========================================================\n"); for (const auto &n : nets()) if (!n.loop) say("{:<19} {}\n", n.mac, n.up ? n.name : "Media disconnected"); return code = 0; }

static int arp(const S &) {
    std::ifstream in("/proc/net/arp");
    S t, was;
    std::getline(in, t);
    while (std::getline(in, t)) {
        std::stringstream s(t);
        S ip, hw, flags, mac, mask, dev;
        s >> ip >> hw >> flags >> mac >> mask >> dev;
        if (dev != was) { was = dev; for (const auto &n : nets()) if (n.name == dev) say("\nInterface: {} --- 0x{:x}\n  Internet Address      Physical Address      Type\n", n.v4.empty() ? dev : n.v4[0], n.index); }
        say("  {:<22}{:<22}{}\n", ip, swap(mac, ':', '-'), flags == "0x6" ? "static" : "dynamic");
    }
    return code = 0;
}

static int netstat(const S &tail) {
    const S f = lower(tail);
    const bool all = f.find('a') != S::npos, pids = f.find('o') != S::npos;
    say("\nActive Connections\n\n  Proto  Local Address          Foreign Address        State{}\n", pids ? "           PID" : "");
    static const char *states[] = {"", "ESTABLISHED", "SYN_SENT", "SYN_RECEIVED", "FIN_WAIT_1", "FIN_WAIT_2", "TIME_WAIT", "CLOSED", "CLOSE_WAIT", "LAST_ACK", "LISTENING", "CLOSING"};
    std::map<S, S> owner;
    if (pids) for (const auto &p : scan("/proc", "*")) if (std::isdigit(static_cast<unsigned char>(p.name[0]))) for (const auto &x : scan("/proc/" + p.name + "/fd", "*", {}, true)) if (x.to.starts_with("socket:[")) owner[x.to.substr(8, x.to.size() - 9)] = p.name;
    for (const auto &[file_, name] : {std::pair{"tcp", "TCP"}, {"tcp6", "TCP"}, {"udp", "UDP"}, {"udp6", "UDP"}}) {
        std::ifstream in(S("/proc/net/") + file_);
        S t;
        std::getline(in, t);
        while (std::getline(in, t) && !stopped) {
            std::stringstream s(t);
            S n, a, b, st, x[4], uid, zero, inode;
            s >> n >> a >> b >> st >> x[0] >> x[1] >> x[2] >> uid >> zero >> inode;
            const auto address = [](const S &h) {
                const auto c = h.find(':');
                const S ip = h.substr(0, c);
                unsigned char raw[16];
                for (std::size_t i = 0; i < ip.size() / 8; ++i) { const unsigned v = unsigned(std::stoul(ip.substr(i * 8, 8), nullptr, 16)); std::memcpy(raw + i * 4, &v, 4); }
                char o[INET6_ADDRSTRLEN];
                inet_ntop(ip.size() == 8 ? AF_INET : AF_INET6, raw, o, sizeof o);
                const long port = std::stol(h.substr(c + 1), nullptr, 16);
                return (ip.size() == 8 ? S(o) : "[" + S(o) + "]") + ":" + std::to_string(port);
            };
            const int k = std::stoi(st, nullptr, 16);
            const bool udp = *name == 'U';
            if (!all && (udp || k == 10)) continue;
            say("  {:<6} {:<22} {:<22} {:<15}{}\n", name, address(a), udp ? "*:*" : address(b), udp ? "" : states[std::clamp(k, 0, 11)], pids ? " " + owner[inode] : S());
        }
    }
    return code = 0;
}

static int systeminfo(const S &) {
    const auto row = [](const S &k, const S &v) { say("{:<27}{}\n", k + ":", v); };
    char h[256] = "";
    gethostname(h, 255);
    utsname u;
    uname(&u);
    struct sysinfo m;
    sysinfo(&m);
    std::map<S, long> mem;
    std::ifstream in("/proc/meminfo");
    for (S t; std::getline(in, t);) mem[t.substr(0, t.find(':'))] = std::atol(t.c_str() + t.find(':') + 1);
    int cpus = 0;
    S model;
    std::ifstream c("/proc/cpuinfo");
    for (S t; std::getline(c, t);) { if (t.starts_with("processor")) ++cpus; if (model.empty() && t.starts_with("model name")) model = trim(t.substr(t.find(':') + 1)); }
    const S d = "/sys/class/dmi/id/";
    struct stat st{};
    stat("/etc/machine-id", &st);
    put("\n");
    row("Host Name", upper(h)), row("OS Name", "Heptane Professional"), row("OS Version", HEPTANE_VERSION " (" + one("/etc/heptane-base") + ")"), row("OS Manufacturer", "Heptane"), row("OS Configuration", "Standalone Workstation"), row("OS Build Type", u.release);
    row("Registered Owner", getpwuid(getuid())->pw_name), row("Original Install Date", when(st.st_mtime)), row("System Boot Time", when(time(nullptr) - m.uptime));
    row("System Manufacturer", one(d + "sys_vendor")), row("System Model", one(d + "product_name")), row("System Type", "x64-based PC"), row("Processor(s)", std::format("{} Processor(s) Installed.\n{:27}[01]: {}", cpus, "", model));
    row("BIOS Version", one(d + "bios_vendor") + " " + one(d + "bios_version") + ", " + one(d + "bios_date")), row("Boot Mode", folder("/sys/firmware/efi") ? "UEFI" : "BIOS"), row("System Drive", "C:"), row("System Locale", std::getenv("LANG") ? std::getenv("LANG") : "C");
    row("Time Zone", [] { char b[4096]; const auto n = readlink("/etc/localtime", b, sizeof b); const S s(b, n > 0 ? std::size_t(n) : 0); const auto i = s.find("zoneinfo/"); return i == S::npos ? S("UTC") : s.substr(i + 9); }());
    row("Total Physical Memory", commas(std::uintmax_t(mem["MemTotal"] / 1024)) + " MB"), row("Available Physical Memory", commas(std::uintmax_t(mem["MemAvailable"] / 1024)) + " MB"), row("Virtual Memory: Max Size", commas(std::uintmax_t((mem["MemTotal"] + mem["SwapTotal"]) / 1024)) + " MB"), row("Virtual Memory: Available", commas(std::uintmax_t((mem["MemAvailable"] + mem["SwapFree"]) / 1024)) + " MB");
    S cards;
    int n = 0;
    for (const auto &x : nets()) if (!x.loop) { ++n, cards += std::format("\n{:27}[{:02}]: {}", "", n, x.title.substr(x.title.find("adapter ") + 8)); for (std::size_t i = 0; i < x.v4.size(); ++i) cards += std::format("\n{:33}[{:02}]: {}", "", i + 1, x.v4[i]); }
    row("Network Card(s)", std::format("{} NIC(s) Installed.{}", n, cards));
    return code = 0;
}

struct Task { S name; int pid; long rss; uid_t uid; };
static std::vector<Task> tasks() {
    std::vector<Task> l;
    for (const auto &p : scan("/proc", "*")) {
        if (!std::isdigit(static_cast<unsigned char>(p.name[0]))) continue;
        const S t = read("/proc/" + p.name + "/status");
        if (t.empty()) continue;
        const auto get = [&](const S &k) { const auto i = t.find("\n" + k + ":"); return i == S::npos ? S() : trim(t.substr(i + k.size() + 2, t.find('\n', i + 1) - i - k.size() - 2)); };
        l.push_back({trim(t.substr(5, t.find('\n') - 5)), std::atoi(p.name.c_str()), std::atol(get("VmRSS").c_str()), p.st.st_uid});
    }
    std::ranges::sort(l, {}, &Task::pid);
    return l;
}

static int tasklist(const S &) {
    put("\nImage Name                     PID Session Name        Session#    Mem Usage\n========================= ======== ================ =========== ============\n");
    for (const auto &t : tasks()) if (stopped) break; else say("{:<25} {:>8} {:<16} {:>11} {:>10} K\n", t.name.substr(0, 25), t.pid, t.uid < 1000 ? "Services" : "Console", t.uid < 1000 ? 0 : 1, commas(std::uintmax_t(t.rss)));
    return code = 0;
}

static int taskkill(const S &tail) {
    const V w = words(tail);
    bool force = false;
    V want;
    for (std::size_t i = 0; i < w.size(); ++i) { if (same(w[i], "/f")) force = true; else if ((same(w[i], "/im") || same(w[i], "/pid")) && i + 1 < w.size()) want.push_back(bare(w[++i])); }
    if (want.empty()) return fail("ERROR: Invalid syntax. Neither /PID nor /IM were specified.\nType \"TASKKILL /?\" for usage.");
    code = 0;
    for (S x : want) {
        const bool id = x.find_first_not_of("0123456789") == S::npos;
        if (lower(x).ends_with(".exe")) x.resize(x.size() - 4);
        bool any = false;
        for (const auto &t : tasks()) {
            if (id ? t.pid != std::atoi(x.c_str()) : !like(x.substr(0, 15), t.name)) continue;
            any = true;
            if (t.pid == getpid() || kill(t.pid, force ? SIGKILL : SIGTERM)) fail(std::format("ERROR: The process \"{}\" with PID {} could not be terminated.\nReason: Access is denied.", t.name, t.pid));
            else if (id) say("SUCCESS: {} the process with PID {}{}.\n", force ? "The process with PID" : "Sent termination signal to", t.pid, force ? " has been terminated" : "");
            else say("SUCCESS: {} the process \"{}\" with PID {}.\n", force ? "Terminated" : "Sent termination signal to", t.name, t.pid);
        }
        if (!any) fail(std::format("ERROR: The process \"{}\" not found.", x), 128);
    }
    return code;
}

static int shutdown(const S &tail) {
    const V w = words(tail);
    S how;
    long wait = 30;
    for (std::size_t i = 0; i < w.size(); ++i) {
        const S f = lower(w[i]);
        if (f.size() < 2 || (f[0] != '/' && f[0] != '-')) continue;
        if (f == "-h" && i + 1 < w.size()) return shell("shutdown " + trim(tail));
        switch (f[1]) {
        case 'a': take("systemctl --user stop heptane-shutdown.timer 2>&1"); return code = 0;
        case 's': how = "systemctl poweroff"; break;
        case 'r': how = "systemctl reboot"; break;
        case 'h': how = "systemctl suspend", wait = 0; break;
        case 'l': return spawn({"gdbus", "call", "--session", "--dest", "org.heptane.Shell", "--object-path", "/Shell", "--method", "org.heptane.Shell.End", ""}, false);
        case 't': if (i + 1 < w.size()) wait = std::atol(w[++i].c_str()); break;
        }
    }
    if (how.empty()) return say("{}\n", help("shutdown")), code = 0;
    if (wait) take(std::format("systemd-run --user --collect --unit=heptane-shutdown --on-active={} {} 2>&1", wait, how)); else take(how);
    return code = 0;
}

static int net(const S &tail) {
    V w = words(tail);
    const S v = w.empty() ? S() : lower(w[0]);
    const S rest = w.size() > 1 ? bare(w[1]) : S();
    if ((v == "start" || v == "stop") && !rest.empty()) { say("The {} service is {}.\n", rest, v == "start" ? "starting" : "stopping"), std::fflush(stdout); const int r = spawn({"systemctl", v, rest}); if (!r) say("The {} service was {} successfully.\n\n", rest, v == "start" ? "started" : "stopped"); return r; }
    if (v == "start") { put("These services are started:\n\n"); for (const auto &s : split(take("systemctl list-units --type=service --state=running --no-legend --plain"), '\n')) { const V p = words(s); S d; for (std::size_t i = 4; i < p.size(); ++i) d += (d.empty() ? "" : " ") + p[i]; say("   {}\n", d); } put("\nThe command completed successfully.\n\n"); return code = 0; }
    if (v == "user") {
        char h[256] = "";
        gethostname(h, 255);
        if (rest.empty()) { say("\nUser accounts for \\\\{}\n\n-------------------------------------------------------------------------------\n", upper(h)); int n = 0; setpwent(); while (const auto *p = getpwent()) if (p->pw_uid >= 1000 && p->pw_uid < 60000) say("{:<25}{}", p->pw_name, ++n % 3 ? "" : "\n"); say("{}The command completed successfully.\n\n", n % 3 ? "\n" : ""); return code = 0; }
        const auto *p = getpwnam(rest.c_str());
        if (!p) return fail("The user name could not be found.\n\nMore help is available by typing NET HELPMSG 2221.\n", 2);
        const auto *g = getgrnam("sudo");
        bool admin = false;
        if (g) for (char **m = g->gr_mem; *m; ++m) admin |= rest == *m;
        say("{:<29}{}\n{:<29}{}\n{:<29}{}\n{:<29}{}\n\nThe command completed successfully.\n\n", "User name", p->pw_name, "Full Name", split(S(p->pw_gecos) + ",", ',')[0], "Home directory", shown(p->pw_dir), "Local Group Memberships", admin ? "*Administrators" : "*Users");
        return code = 0;
    }
    if (v == "share" || v == "use" || v == "view") return shell(v == "use" ? "gio mount -l" : "smbclient -L localhost -N 2> /dev/null || true");
    return say("{}\n", help("net")), code = 1;
}

static int sfc(const S &tail) {
    if (lower(tail).find("scannow") == S::npos && lower(tail).find("verifyonly") == S::npos) return say("{}\n", help("sfc")), code = 0;
    put("\nBeginning system scan.  This process will take some time.\n\n"), std::fflush(stdout);
    S bad;
    for (const auto &l : split(take("dpkg --verify 2> /dev/null"), '\n')) if (l.size() > 12 && l.substr(9, 2).find('c') == S::npos) bad += l.substr(l.find('/')) + "\n";
    put("Verification 100% complete.\n");
    put(bad.empty() ? "Resource Protection did not find any integrity violations.\n" : "Resource Protection found integrity violations:\n\n" + bad);
    return code = !bad.empty();
}

static int runas(const S &tail) { S t; for (const auto &w : words(tail)) if (w[0] != '/') t += (t.empty() ? "" : " ") + bare(w); return t.empty() ? wrong() : spawn({"pkexec", "/bin/bash", "-c", t}); }
static int logoff(const S &) { return shutdown("/l"); }

static int msg(const S &tail) { V w = words(tail); S t; for (std::size_t i = 1; i < w.size(); ++i) t += (i > 1 ? " " : "") + bare(w[i]); return t.empty() ? wrong() : spawn({"notify-send", "Message from " + S(getpwuid(getuid())->pw_name), t}, false); }

static int listing(const S &tail) { if (!trim(tail).empty()) { const S n = lower(trim(tail)); if (help(n)) say("{}\n", help(n)); else say("This command is not supported by the help utility.  Try \"{} --help\".\n", n); return code = 0; } helpAll(); return code = 0; }

struct Entry { Tool run; const char *text; };
static const std::map<S, Entry> &table() {
    static const std::map<S, Entry> t{
        {"arp", {arp, "Displays the IP-to-Physical address translation table."}},
        {"attrib", {attrib, "Displays or changes file attributes."}},
        {"call", {nullptr, "Calls one batch program from another."}},
        {"cd", {nullptr, "Displays the name of or changes the current directory."}},
        {"choice", {choice, "Waits for one of a set of keys."}},
        {"clip", {clip, "Copies its input to the clipboard."}},
        {"cls", {cls, "Clears the screen."}},
        {"cmd", {nullptr, "Starts a new instance of the command interpreter."}},
        {"color", {color, "Sets the default console foreground and background colors."}},
        {"control", {applet, "Opens Control Panel."}},
        {"copy", {copy, "Copies one or more files to another location."}},
        {"date", {date, "Displays or sets the date."}},
        {"del", {del, "Deletes one or more files."}},
        {"dir", {dir, "Displays a list of files and subdirectories in a directory."}},
        {"doskey", {nullptr, "Edits command lines, recalls commands, and creates macros."}},
        {"echo", {nullptr, "Displays messages, or turns command echoing on or off."}},
        {"erase", {del, "Deletes one or more files."}},
        {"exit", {nullptr, "Quits the command interpreter."}},
        {"explorer", {explorer, "Opens a folder window."}},
        {"fc", {fc, "Compares two files and displays the differences between them."}},
        {"find", {find, "Searches for a text string in a file or files."}},
        {"findstr", {findstr, "Searches for strings in files."}},
        {"for", {nullptr, "Runs a specified command for each file in a set of files."}},
        {"getmac", {getmac, "Displays the network adapters' physical addresses."}},
        {"goto", {nullptr, "Directs the command interpreter to a labeled line in a batch program."}},
        {"help", {listing, "Provides help information for commands."}},
        {"hostname", {hostname, "Displays the name of the computer."}},
        {"if", {nullptr, "Performs conditional processing in batch programs."}},
        {"ipconfig", {ipconfig, "Displays the network configuration."}},
        {"logoff", {logoff, "Logs off."}},
        {"md", {md, "Creates a directory."}},
        {"mkdir", {md, "Creates a directory."}},
        {"mklink", {mklink, "Creates symbolic links and hard links."}},
        {"mode", {mode, "Sets the size of the console."}},
        {"move", {move, "Moves one or more files from one directory to another directory."}},
        {"msg", {msg, "Sends a message to a user."}},
        {"net", {net, "Starts, stops and lists services, and lists users."}},
        {"netstat", {netstat, "Displays network connections."}},
        {"nslookup", {nslookup, "Looks up the address of a host name."}},
        {"path", {nullptr, "Displays or sets a search path for executable files."}},
        {"pause", {pause, "Suspends processing of a batch file and displays a message."}},
        {"ping", {ping, "Tests the connection to a computer.  PING [-t] [-n count] [-l size] [-i TTL] [-w timeout] [-4] [-6] target"}},
        {"popd", {nullptr, "Restores the previous value of the current directory saved by PUSHD."}},
        {"prompt", {nullptr, "Changes the command prompt."}},
        {"pushd", {nullptr, "Saves the current directory then changes it."}},
        {"rd", {rd, "Removes a directory."}},
        {"rem", {nullptr, "Records comments (remarks) in batch files."}},
        {"ren", {ren, "Renames a file or files."}},
        {"rename", {ren, "Renames a file or files."}},
        {"rmdir", {rd, "Removes a directory."}},
        {"runas", {runas, "Runs a program as an administrator."}},
        {"set", {nullptr, "Displays, sets, or removes environment variables."}},
        {"setlocal", {nullptr, "Begins localization of environment changes in a batch file."}},
        {"sfc", {sfc, "Scans the integrity of all system files.  SFC /SCANNOW"}},
        {"shift", {nullptr, "Shifts the position of replaceable parameters in batch files."}},
        {"shutdown", {shutdown, "Shuts down the computer.  SHUTDOWN [/s | /r | /l | /h | /a] [/t seconds]"}},
        {"sort", {sort, "Sorts input."}},
        {"start", {start, "Starts a separate window to run a specified program or command."}},
        {"systeminfo", {systeminfo, "Displays machine specific properties and configuration."}},
        {"taskkill", {taskkill, "Ends one or more processes.  TASKKILL [/f] {/im name | /pid number}"}},
        {"tasklist", {tasklist, "Displays all currently running tasks."}},
        {"time", {hour, "Displays or sets the system time."}},
        {"timeout", {timeout, "Waits for a number of seconds, or for a key press."}},
        {"title", {nullptr, "Sets the window title."}},
        {"tracert", {tracert, "Traces the route to a computer.  TRACERT [-d] [-h maximum_hops] target"}},
        {"tree", {tree, "Graphically displays the directory structure of a drive or path."}},
        {"type", {type, "Displays the contents of a text file."}},
        {"ver", {ver, "Displays the version."}},
        {"vol", {vol, "Displays a disk volume label and serial number."}},
        {"where", {where, "Displays the location of files in the search path."}},
        {"whoami", {whoami, "Displays the current user."}},
        {"xcopy", {xcopy, "Copies files and directory trees."}},
    };
    return t;
}

Tool tool(const S &name) { const auto i = table().find(name); return i == table().end() ? nullptr : i->second.run; }
const char *help(const S &name) { const auto i = table().find(name == "chdir" ? "cd" : name); return i == table().end() ? nullptr : i->second.text; }
void helpAll() { put("For more information on a specific command, type HELP command-name\n"); for (const auto &[k, v] : table()) if (S(v.text).find("  ") == S::npos) say("{:<15}{}\n", upper(k), v.text); else say("{:<15}{}\n", upper(k), S(v.text).substr(0, S(v.text).find("  "))); }

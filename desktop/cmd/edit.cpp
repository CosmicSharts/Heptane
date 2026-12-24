#include "base.h"
#include <cwchar>
#include <poll.h>

struct Text {
    std::vector<S> c;
    static Text of(const S &s) {
        Text t;
        for (std::size_t i = 0; i < s.size();) {
            const auto b = static_cast<unsigned char>(s[i]);
            const std::size_t n = std::min<std::size_t>(b < 0x80 ? 1 : b < 0xe0 ? 2 : b < 0xf0 ? 3 : 4, s.size() - i);
            t.c.push_back(s.substr(i, n)), i += n;
        }
        return t;
    }
    S str(std::size_t a = 0, std::size_t b = SIZE_MAX) const { S s; for (auto i = a; i < std::min(b, c.size()); ++i) s += c[i]; return s; }
};

static int cells(const S &c) { wchar_t w; std::mbstate_t m{}; return std::mbrtowc(&w, c.data(), c.size(), &m) == std::size_t(-1) ? 1 : std::max(0, wcwidth(w)); }

static bool key(char &c, int ms = -1) { pollfd p{0, POLLIN, 0}; while (poll(&p, 1, ms) < 0 && errno == EINTR) if (stopped) return false; return (p.revents & (POLLIN | POLLHUP)) && read(0, &c, 1) == 1; }

static S press() {
    char c;
    if (!key(c)) return "eof";
    if (c == '\033') {
        if (!key(c, 25)) return "esc";
        if (c != '[' && c != 'O') return "";
        S s(1, c);
        while (key(c, 25)) { s += c; if ((c >= '@' && c <= '~') && !(s.size() == 2 && c == '[')) break; }
        static const std::map<S, S> k{{"[A", "up"}, {"[B", "down"}, {"[C", "right"}, {"[D", "left"}, {"OA", "up"}, {"OB", "down"}, {"OC", "right"}, {"OD", "left"}, {"[H", "home"}, {"[F", "end"}, {"OH", "home"}, {"OF", "end"}, {"[1~", "home"}, {"[4~", "end"}, {"[2~", "insert"}, {"[3~", "delete"}, {"[5~", "first"}, {"[6~", "last"},
                                      {"[1;5C", "next"}, {"[1;5D", "back"}, {"[1;5H", "chop"}, {"[1;5F", "cut"}, {"[Z", "reverse"}, {"OP", "f1"}, {"OR", "f3"}, {"[11~", "f1"}, {"[13~", "f3"}, {"[15~", "up"}, {"[18~", "f7"}, {"[19~", "f8"}, {"[20~", "f9"}};
        const auto i = k.find(s);
        return i == k.end() ? "" : i->second;
    }
    switch (c) {
    case 3: return "break";
    case 4: return "eof";
    case 8: case 127: return "rub";
    case 9: return "tab";
    case 10: case 13: return "enter";
    case 1: return "home";
    case 5: return "end";
    case 11: return "cut";
    case 21: return "chop";
    case 23: return "word";
    }
    if (static_cast<unsigned char>(c) < 32) return "";
    S s(1, c);
    const auto b = static_cast<unsigned char>(c);
    for (int n = b < 0xc0 ? 0 : b < 0xe0 ? 1 : b < 0xf0 ? 2 : 3; n-- > 0 && key(c, 50);) s += c;
    return "=" + s;
}

static V options(const S &word, bool first) {
    S w = bare(word);
    if (w == "~") w = "~/";
    const auto cut = w.find_last_of("\\/:");
    const S lead = cut == S::npos ? S() : w.substr(0, cut + 1), part = cut == S::npos ? w : w.substr(cut + 1);
    const S mask = part.find_first_of("*?") == S::npos ? part + "*" : part;
    std::error_code e;
    V l;
    const S from = lead.empty() ? S(".") : real(lead.ends_with(':') ? lead : lead + ".");
    const bool top = rooted(from);
    for (const auto &f : fs::directory_iterator(from, e))
        if (const S raw = f.path().filename().string(), n = top ? label(raw) : raw; (n[0] != '.' || part.starts_with('.')) && !(top && paths::quiet("/" + raw)) && like(mask, n)) l.push_back(lead + n);
    std::ranges::sort(l, [](const S &a, const S &b) { return lower(a) < lower(b); });
    if (first && lead.empty() && part.size() > 1)
        for (const auto &d : split(std::getenv("PATH") ? std::getenv("PATH") : "", ':')) for (const auto &f : fs::directory_iterator(d, e)) if (const S n = f.path().filename().string(); n.starts_with(part) && std::ranges::find(l, n) == l.end()) l.push_back(n);
    for (auto &x : l) if (x.find_first_of(" &()^=;,+'") != S::npos) x = "\"" + x + "\"";
    return l;
}

S readline(const S &prompt) {
    cook(true);
    put(prompt);
    const S tail = prompt.substr(prompt.rfind('\n') + 1);
    int lead = 0;
    for (const auto &c : Text::of(tail).c) lead += cells(c);
    Text t;
    std::size_t at = 0, seek = SIZE_MAX;
    std::size_t up = history.size();
    bool over = false;
    int row = 0;
    V found;
    std::size_t pick = 0, head = 0;
    S draft;
    std::fflush(stdout);

    const auto place = [&](std::size_t n, int width) {
        int x = lead;
        for (std::size_t i = 0; i < n; ++i) { const int w = cells(t.c[i]); if (x % width + w > width) x += width - x % width; x += w; }
        return x;
    };
    const auto draw = [&] {
        const int w = columns(), end = place(t.c.size(), w), here = place(at, w);
        S o;
        if (row) o += std::format("\033[{}A", row);
        o += "\r";
        if (lead % w) o += std::format("\033[{}C", lead % w);
        o += t.str() + "\033[J";
        if (end && end % w == 0) o += "\r\n";
        if (const int d = end / w - here / w) o += std::format("\033[{}A", d);
        o += "\r";
        if (here % w) o += std::format("\033[{}C", here % w);
        row = here / w - lead / w;
        put(o), std::fflush(stdout);
    };
    const auto set = [&](const S &s) { t = Text::of(s), at = t.c.size(); };

    for (;;) {
        const S k = press();
        if (k.empty()) continue;
        const bool tab = k == "tab" || k == "reverse";
        if (!tab) found.clear();
        if (k != "f8") seek = SIZE_MAX;
        if (k == "enter" || k == "break" || k == "eof") {
            if (k == "eof" && !t.c.empty()) continue;
            at = t.c.size(), draw();
            put(k == "break" ? "^C\n" : "\n"), std::fflush(stdout);
            cook(false);
            if (k == "break") { stopped = 1; return {}; }
            if (k == "eof") { quitting = true; return {}; }
            const S s = t.str();
            if (!trim(s).empty() && (history.empty() || history.back() != s)) { history.push_back(s); if (history.size() > 500) history.erase(history.begin()); }
            return s;
        }
        if (k[0] == '=') {
            const S c = k.substr(1);
            if (over && at < t.c.size()) t.c[at] = c; else t.c.insert(t.c.begin() + long(at), c);
            if (++at == t.c.size() && place(at, columns()) % columns() && !over) { put(c); if (pollfd p{0, POLLIN, 0}; !poll(&p, 1, 0)) std::fflush(stdout); row = place(at, columns()) / columns() - lead / columns(); continue; }
        } else if (tab) {
            if (found.empty()) {
                const S s = t.str(0, at);
                bool in = false;
                std::size_t from = 0;
                const auto c = Text::of(s).c;
                for (std::size_t i = 0; i < c.size(); ++i) { if (c[i] == "\"") in = !in; else if (!in && (c[i] == " " || c[i] == ">" || c[i] == "<" || c[i] == "|" || c[i] == "&")) from = i + 1; }
                const S verb = lower(trim(t.str(0, from)));
                found = options(t.str(from, at), verb.empty());
                if (verb == "cd" || verb == "chdir" || verb == "rd" || verb == "rmdir" || verb == "pushd") std::erase_if(found, [](const S &f) { return !fs::is_directory(real(f)); });
                if (found.empty()) { put("\a"), std::fflush(stdout); continue; }
                head = from, pick = k == "tab" ? 0 : found.size() - 1;
            } else pick = (pick + (k == "tab" ? 1 : found.size() - 1)) % found.size();
            const auto n = Text::of(found[pick]).c;
            t.c.erase(t.c.begin() + long(head), t.c.begin() + long(at)), t.c.insert(t.c.begin() + long(head), n.begin(), n.end()), at = head + n.size();
        } else if (k == "left") at -= at > 0;
        else if (k == "right" || k == "f1") { if (at < t.c.size()) ++at; else if (!history.empty()) if (const auto l = Text::of(history.back()); l.c.size() > at) t.c.push_back(l.c[at++]); }
        else if (k == "f3") { if (!history.empty()) if (const auto l = Text::of(history.back()); l.c.size() > at) t.c.resize(at), t.c.insert(t.c.end(), l.c.begin() + long(at), l.c.end()), at = t.c.size(); }
        else if (k == "home") at = 0;
        else if (k == "end") at = t.c.size();
        else if (k == "back") { while (at && t.c[at - 1] == " ") --at; while (at && t.c[at - 1] != " ") --at; }
        else if (k == "next") { while (at < t.c.size() && t.c[at] != " ") ++at; while (at < t.c.size() && t.c[at] == " ") ++at; }
        else if (k == "rub") { if (at) t.c.erase(t.c.begin() + long(--at)); }
        else if (k == "delete") { if (at < t.c.size()) t.c.erase(t.c.begin() + long(at)); }
        else if (k == "chop") t.c.erase(t.c.begin(), t.c.begin() + long(at)), at = 0;
        else if (k == "cut") t.c.resize(at);
        else if (k == "word") { auto a = at; while (a && t.c[a - 1] == " ") --a; while (a && t.c[a - 1] != " ") --a; t.c.erase(t.c.begin() + long(a), t.c.begin() + long(at)), at = a; }
        else if (k == "esc") set({});
        else if (k == "insert") { over = !over, put(over ? "\033[1 q" : "\033[3 q"), std::fflush(stdout); continue; }
        else if (k == "up" || k == "first") { if (history.empty()) continue; if (up == history.size()) draft = t.str(); up = k == "first" ? 0 : up ? up - 1 : 0, set(history[up]); }
        else if (k == "down" || k == "last") { if (history.empty() || up >= history.size()) continue; up = k == "last" ? history.size() - 1 : up + 1, set(up < history.size() ? history[up] : draft); }
        else if (k == "f8") {
            if (seek == SIZE_MAX) seek = history.size();
            const S s = lower(t.str(0, at));
            for (std::size_t n = 0; n < history.size(); ++n) { seek = seek ? seek - 1 : history.size() - 1; if (lower(history[seek]).starts_with(s)) { const auto keep = at; set(history[seek]), at = std::min(keep, t.c.size()); break; } }
        } else if (k == "f7" || k == "f9") {
            if (history.empty()) continue;
            S all;
            for (const auto &h : history) all += h + "\n";
            const S r = ask(k == "f7" ? "history" : "number", all);
            const int n = r.size() > 1 ? std::atoi(r.c_str() + 1) : -1;
            if (n < 0 || n >= int(history.size())) continue;
            set(history[std::size_t(n)]), up = std::size_t(n);
            if (r[0] == '!') { draw(), put("\n"), std::fflush(stdout), cook(false); return history[std::size_t(n)]; }
        }
        draw();
    }
}

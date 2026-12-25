#include "base.h"
#include <clocale>
#include <langinfo.h>
#include <pwd.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/utsname.h>

extern char **environ;

static termios plain;
static bool tty = false, delayed = false;
static std::vector<fs::path> stack;
static std::map<S, S> macros;
static S last;

struct Batch { S file; V lines, argv; std::size_t at = 0; std::vector<V> saved; Batch *up = nullptr; };
static Batch *batch = nullptr;

S commas(std::uintmax_t n) {
    S s = std::to_string(n);
    for (int i = int(s.size()) - 3; i > 0; i -= 3) s.insert(std::size_t(i), ",");
    return s;
}

S home() { const char *h = std::getenv("HOME"); return h && *h ? h : getpwuid(getuid())->pw_dir; }

struct Drive { char letter; S path; };
static const std::vector<Drive> &drives() {
    static const std::vector<Drive> d = [] {
        std::vector<Drive> l;
        S t = take("gdbus call --session --dest org.heptane.Shell --object-path /Shell --method org.heptane.Shell.Drives 2> /dev/null");
        if (const auto a = t.find('\''), b = t.rfind('\''); a != t.npos && b > a)
            for (const auto &e : split(t.substr(a + 1, b - a - 1), '|')) if (e.size() > 1) l.push_back({e[0], e.substr(1)});
        return l;
    }();
    return d;
}

S shown(const S &path) {
    S p = path;
    if (p.starts_with("/media/") || p.starts_with("/mnt/") || p.starts_with("/run/media/"))
        for (const auto &d : drives()) if (p == d.path || p.starts_with(d.path + "/")) return S(1, d.letter) + ":\\" + swap(p.size() > d.path.size() ? p.substr(d.path.size() + 1) : S(), '/', '\\');
    return "C:" + swap(paths::shown(p), '/', '\\');
}

bool rooted(const S &dir) { struct stat a, b; return !stat(dir.empty() ? "." : dir.c_str(), &a) && !stat("/", &b) && a.st_dev == b.st_dev && a.st_ino == b.st_ino; }
S label(const S &name) { return paths::shown("/" + name).substr(1); }

static S here() { std::error_code e; const auto p = fs::current_path(e); return e ? S("/") : p.string(); }

static S fit(const S &p) {
    struct stat st;
    if (!lstat(p.c_str(), &st)) return p;
    fs::path at = p[0] == '/' ? "/" : ".";
    for (const auto &part : fs::path(p)) {
        const S s = part.string();
        if (s == "/" || s.empty()) continue;
        fs::path next = at / s;
        if (s != "." && s != ".." && lstat(next.c_str(), &st))
            if (DIR *d = opendir(at.c_str())) {
                while (const auto *e = readdir(d)) if (same(e->d_name, s)) { next = at / e->d_name; break; }
                closedir(d);
            }
        at = next;
    }
    S r = at.string();
    return p[0] != '/' && r.starts_with("./") ? r.substr(2) : r;
}

S real(S p) {
    p = bare(p);
    if (p.empty()) return p;
    if (p == "~" || p.starts_with("~/")) p = home() + p.substr(1);
    if (p.size() > 1 && p[1] == ':' && std::isalpha(static_cast<unsigned char>(p[0]))) {
        const char l = char(std::toupper(p[0]));
        S rest = swap(p.substr(2), '\\', '/');
        if (l == 'C') p = rest.empty() ? "." : rest;
        else {
            p.clear();
            for (const auto &d : drives()) if (d.letter == l) p = d.path + (rest.starts_with("/") ? "" : "/") + rest;
            if (p.empty()) return "/nonexistent";
        }
    }
    p = swap(p, '\\', '/');
    if (p[0] == '/') p = paths::real(p);
    else if (const S r = paths::real("/" + p).substr(1); r != p && rooted(".")) p = r;
    while (p.size() > 1 && p.ends_with('/')) p.pop_back();
    return fit(p);
}

bool like(SV m, SV n) {
    if (m == "*.*") return true;
    std::size_t i = 0, j = 0, star = SV::npos, mark = 0;
    while (j < n.size()) {
        if (i < m.size() && (m[i] == '?' || std::tolower(static_cast<unsigned char>(m[i])) == std::tolower(static_cast<unsigned char>(n[j])))) ++i, ++j;
        else if (i < m.size() && m[i] == '*') star = i++, mark = j;
        else if (star != SV::npos) i = star + 1, j = ++mark;
        else return false;
    }
    while (i < m.size() && m[i] == '*') ++i;
    return i == m.size();
}

S when(time_t t, bool date, bool clock) {
    static const S d = [] { S f = nl_langinfo(D_FMT); if (const auto i = f.find("%y"); i != f.npos) f[i + 1] = 'Y'; return f == "%m/%d/%Y" || f.size() > 3 ? f : S("%m/%d/%Y"); }();
    static const bool half = *nl_langinfo(T_FMT_AMPM) && S(nl_langinfo(T_FMT)).find("%H") == S::npos;
    char b[80] = "";
    tm m;
    localtime_r(&t, &m);
    std::strftime(b, sizeof b, ((date ? d : S()) + (date && clock ? "  " : "") + (clock ? half ? "%I:%M %p" : "%H:%M" : "")).c_str(), &m);
    return b;
}

S var(const S &name) {
    const S n = upper(name);
    char host[256] = "";
    if (n == "CD") return shown(here());
    if (n == "ERRORLEVEL") return std::to_string(code);
    if (n == "RANDOM") return std::to_string(std::rand() & 32767);
    if (n == "DATE") { char d[8]; const time_t t = time(nullptr); std::strftime(d, sizeof d, "%a ", localtime(&t)); return d + when(t, true, false); }
    if (n == "TIME") { timespec t; clock_gettime(CLOCK_REALTIME, &t); char b[16]; std::strftime(b, sizeof b, "%H:%M:%S", localtime(&t.tv_sec)); return std::format("{}.{:02}", b, t.tv_nsec / 10000000); }
    for (char **e = environ; *e; ++e) if (const char *q = std::strchr(*e, '='); q && same(SV(*e, std::size_t(q - *e)), name)) return q + 1;
    if (n == "USERPROFILE") return shown(home());
    if (n == "HOMEDRIVE" || n == "SYSTEMDRIVE") return "C:";
    if (n == "HOMEPATH") return shown(home()).substr(2);
    if (n == "USERNAME") return getpwuid(getuid())->pw_name;
    if (n == "COMPUTERNAME") { gethostname(host, sizeof host - 1); return upper(host); }
    if (n == "SYSTEMROOT" || n == "WINDIR") return shown("/usr");
    if (n == "PROGRAMFILES" || n == "PROGRAMFILES(X86)" || n == "PROGRAMW6432") return shown("/opt");
    if (n == "COMSPEC") return shown("/usr/lib/heptane/cmd");
    if (n == "TEMP" || n == "TMP") return shown("/tmp");
    if (n == "APPDATA") return shown(home() + "/.config");
    if (n == "LOCALAPPDATA") return shown(home() + "/.local/share");
    if (n == "PUBLIC" || n == "ALLUSERSPROFILE") return shown("/home");
    if (n == "OS") return "Windows_NT";
    if (n == "PROCESSOR_ARCHITECTURE") return "AMD64";
    if (n == "NUMBER_OF_PROCESSORS") return std::to_string(sysconf(_SC_NPROCESSORS_ONLN));
    return {};
}

void setvar(const S &name, const S &value) {
    S n = name;
    for (char **e = environ; *e; ++e) if (const char *q = std::strchr(*e, '='); q && same(SV(*e, std::size_t(q - *e)), name)) n = S(*e, std::size_t(q - *e));
    value.empty() ? unsetenv(n.c_str()) : setenv(n.c_str(), value.c_str(), 1);
}

V words(SV t) {
    V v;
    S w;
    bool in = false, any = false;
    for (char c : t) {
        if (c == '"') in = !in, any = true, w += c;
        else if (!in && std::isspace(static_cast<unsigned char>(c))) { if (any) v.push_back(w); w.clear(), any = false; }
        else w += c, any = true;
    }
    if (any) v.push_back(w);
    return v;
}

bool Args::has(SV f) const { return std::ranges::any_of(flags, [&](const S &x) { return same(x.substr(0, f.size()), f) && (x.size() == f.size() || x[f.size()] == ':'); }); }
S Args::value(SV f) const { for (const auto &x : flags) if (same(x.substr(0, f.size()), f)) return x.size() > f.size() ? x.substr(f.size() + (x[f.size()] == ':')) : S(); return {}; }

Args args(SV t) {
    Args a;
    for (auto w : words(t)) {
        struct stat st;
        if (w.size() > 1 && w[0] == '/' && (w.size() < 3 || lstat(w.c_str(), &st))) {
            for (std::size_t i = 0; i < w.size();) {
                const auto n = std::min(w.find('/', i + 1), w.size());
                a.flags.push_back(w.substr(i + 1, n - i - 1)), i = n;
            }
        } else a.rest.push_back(w);
    }
    return a;
}

S take(const S &command) {
    S r;
    std::fflush(stdout);
    if (FILE *f = popen(command.c_str(), "re")) { char b[4096]; for (std::size_t n; (n = std::fread(b, 1, sizeof b, f)) > 0;) r.append(b, n); pclose(f); }
    return r;
}

S ask(const S &verb, const S &data) {
    const char *at = std::getenv("HEPTANE_CONSOLE");
    if (!at) return {};
    sockaddr_un a{AF_UNIX, {}};
    std::strncpy(a.sun_path, at, sizeof a.sun_path - 1);
    const int f = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    S r;
    if (!connect(f, reinterpret_cast<sockaddr *>(&a), sizeof a)) {
        const S m = std::format("{} {}\n{}", verb, data.size(), data);
        if (write(f, m.data(), m.size()) == ssize_t(m.size())) { char b[4096]; for (ssize_t n; (n = read(f, b, sizeof b)) > 0;) r.append(b, std::size_t(n)); }
    }
    close(f);
    return r;
}

int columns() { winsize w; return ioctl(1, TIOCGWINSZ, &w) || !w.ws_col ? 80 : w.ws_col; }

void cook(bool raw) {
    if (!tty) return;
    termios t = plain;
    if (raw) t.c_lflag &= ~tcflag_t(ICANON | ECHO | ISIG | IEXTEN), t.c_iflag &= ~tcflag_t(ICRNL | IXON), t.c_cc[VMIN] = 1, t.c_cc[VTIME] = 0;
    tcsetattr(0, TCSADRAIN, &t);
}

void caption(const S &extra) { if (tty && !child) say("\033]2;{}{}\007", title, extra.empty() ? S() : " - " + extra), std::fflush(stdout); }

S line(const S &prompt) {
    put(prompt), std::fflush(stdout);
    S s;
    char c;
    while (read(0, &c, 1) == 1 && c != '\n') if (c != '\r') s += c;
    if (stopped) put("\n");
    return s;
}

bool sure(const S &q, bool *all) {
    while (!stopped) {
        const S a = lower(trim(line(q)));
        if (a.starts_with('y')) return true;
        if (all && a.starts_with('a')) return *all = true;
        if (a.starts_with('n') || !isatty(0)) break;
    }
    return false;
}

S found(const S &p) {
    if (p.empty()) return {};
    if (p.find('/') != S::npos) return !access(p.c_str(), X_OK) && !fs::is_directory(p) ? p : S();
    for (const auto &d : split(std::getenv("PATH") ? std::getenv("PATH") : "/usr/bin:/bin", ':'))
        if (const S f = d + "/" + p; !access(f.c_str(), X_OK) && !fs::is_directory(f)) return f;
    return {};
}

static int settle(int st) {
    if (WIFSIGNALED(st)) { if (WTERMSIG(st) == SIGINT) stopped = 1, put("^C\n"); return code = 128 + WTERMSIG(st); }
    return code = WEXITSTATUS(st);
}

static void own() { for (int s : {SIGINT, SIGQUIT, SIGTSTP, SIGTTOU, SIGTTIN, SIGCHLD}) std::signal(s, SIG_DFL); }

int spawn(const V &argv, bool wait) {
    std::fflush(stdout);
    const pid_t p = fork();
    if (!p) {
        if (!child) setpgid(0, 0);
        if (wait && tty && !child) tcsetpgrp(0, getpid());
        own();
        if (!wait) { setsid(); const int n = open("/dev/null", O_RDWR); for (int i = 0; i < 3; ++i) dup2(n, i); }
        std::vector<char *> a;
        for (const auto &s : argv) a.push_back(const_cast<char *>(s.c_str()));
        a.push_back(nullptr);
        execvp(a[0], a.data());
        _exit(127);
    }
    if (!child) setpgid(p, p);
    if (!wait) return code = 0;
    if (tty && !child) tcsetpgrp(0, p);
    int st = 0;
    while (waitpid(p, &st, WUNTRACED) < 0 && errno == EINTR) {}
    if (WIFSTOPPED(st)) kill(-p, SIGCONT), kill(-p, SIGHUP), waitpid(p, &st, 0);
    if (tty && !child) tcsetpgrp(0, getpgrp()), cook(false);
    return settle(st);
}

int shell(const S &text) { return spawn({"/bin/bash", "-c", text}); }

static S slice(const S &v, const S &how) {
    if (how.starts_with("~")) {
        const auto c = how.find(',');
        long a = std::strtol(how.c_str() + 1, nullptr, 10), n = long(v.size());
        a = a < 0 ? std::max(0l, n + a) : std::min(a, n);
        long len = c == S::npos ? n - a : std::strtol(how.c_str() + c + 1, nullptr, 10);
        if (len < 0) len = std::max(0l, n - a + len);
        return v.substr(std::size_t(a), std::size_t(len));
    }
    const auto e = how.find('=');
    if (e == S::npos || !e) return v;
    S from = how.substr(0, e), to = how.substr(e + 1), r;
    if (from[0] == '*') { const auto i = lower(v).find(lower(from.substr(1))); return i == S::npos ? v : to + v.substr(i + from.size() - 1); }
    for (std::size_t i = 0; i < v.size();) if (same(SV(v).substr(i, from.size()), from)) r += to, i += from.size(); else r += v[i++];
    return r;
}

static S describe(const S &how, S v) {
    v = bare(v);
    if (how.empty()) return v;
    const fs::path p = fs::absolute(real(v));
    const S w = shown(p.string()), ext = p.extension().string(), stem = p.stem().string();
    struct stat st{};
    stat(p.c_str(), &st);
    S r;
    for (char c : lower(how)) {
        if (c == 'f') r += w;
        else if (c == 'd') r += w.substr(0, 2);
        else if (c == 'p') r += w.substr(2, w.rfind('\\') - 1);
        else if (c == 'n') r += stem;
        else if (c == 'x') r += ext;
        else if (c == 't') r += when(st.st_mtime);
        else if (c == 'z') r += std::to_string(st.st_size);
    }
    return r;
}

static S expand(const S &s, char mark = '%') {
    S r;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] != mark) { r += s[i]; continue; }
        if (mark == '%' && batch) {
            const char n = i + 1 < s.size() ? s[i + 1] : 0;
            if (n == '%') { r += '%', ++i; continue; }
            if (n == '*') { for (std::size_t k = 1; k < batch->argv.size(); ++k) r += (k > 1 ? " " : "") + batch->argv[k]; ++i; continue; }
            if (std::isdigit(static_cast<unsigned char>(n))) { if (const auto k = std::size_t(n - '0'); k < batch->argv.size()) r += batch->argv[k]; ++i; continue; }
            if (n == '~') {
                std::size_t k = i + 2;
                while (k < s.size() && std::isalpha(static_cast<unsigned char>(s[k]))) ++k;
                if (k < s.size() && std::isdigit(static_cast<unsigned char>(s[k]))) { if (const auto q = std::size_t(s[k] - '0'); q < batch->argv.size()) r += describe(s.substr(i + 2, k - i - 2), batch->argv[q]); i = k; continue; }
            }
        }
        const auto e = s.find(mark, i + 1);
        if (e == S::npos || e == i + 1) { r += s[i]; continue; }
        const S in = s.substr(i + 1, e - i - 1), name = in.substr(0, in.find(':'));
        const S v = var(name);
        if (v.empty() && !batch && mark == '%') { r += s[i]; continue; }
        r += name.size() < in.size() ? slice(v, in.substr(name.size() + 1)) : v;
        i = e;
    }
    return r;
}

struct Redir { int fd; char how; S to; };
struct Node {
    enum Kind { None, Simple, Seq, And, Or, Pipe, Group, If, For } kind = None;
    S text, raw, test;
    V set;
    bool no = false, any = false;
    char loop = 0, letter = 0;
    S options;
    std::vector<Redir> redirs;
    std::unique_ptr<Node> a, b;
};
using P = std::unique_ptr<Node>;

struct Parser {
    const S &s;
    std::size_t i = 0;
    int depth = 0;
    bool open = false, bad = false;

    char at(std::size_t n = 0) const { return i + n < s.size() ? s[i + n] : '\0'; }
    void gap() { while (at() == ' ' || at() == '\t' || at() == '\n' || at() == ';' || at() == '@') ++i; }
    void space() { while (at() == ' ' || at() == '\t') ++i; }
    bool word(SV w) {
        space();
        if (!same(SV(s).substr(i, w.size()), w)) return false;
        const char c = at(w.size());
        if (c && !std::isspace(static_cast<unsigned char>(c)) && c != '(' && c != '/') return false;
        i += w.size();
        return true;
    }
    static P node(Node::Kind k, P a = {}, P b = {}) { auto n = std::make_unique<Node>(); n->kind = k, n->a = std::move(a), n->b = std::move(b); return n; }

    P seq() {
        P l = either();
        for (;;) {
            space();
            if (at() == '&' || at() == '\n') { ++i; gap(); if (!at() || (at() == ')' && depth)) break; l = node(Node::Seq, std::move(l), either()); }
            else break;
        }
        return l;
    }
    P either() { P l = both(); for (space(); at() == '|' && at(1) == '|'; space()) i += 2, l = node(Node::Or, std::move(l), both()); return l; }
    P both() { P l = pipe(); for (space(); at() == '&' && at(1) == '&'; space()) i += 2, l = node(Node::And, std::move(l), pipe()); return l; }
    P pipe() { P l = unit(); for (space(); at() == '|' && at(1) != '|'; space()) ++i, l = node(Node::Pipe, std::move(l), unit()); return l; }

    bool redirect(Node &n) {
        std::size_t k = i;
        int fd = -1;
        if (std::isdigit(static_cast<unsigned char>(s[k])) && k + 1 < s.size() && (s[k + 1] == '>' || s[k + 1] == '<')) { if (k && !std::isspace(static_cast<unsigned char>(s[k - 1])) && s[k - 1] != ')') return false; fd = s[k++] - '0'; }
        if (s[k] != '>' && s[k] != '<') return false;
        char how = s[k++];
        if (how == '>' && k < s.size() && s[k] == '>') how = 'a', ++k;
        if (fd < 0) fd = how == '<' ? 0 : 1;
        if (k < s.size() && s[k] == '&') { n.redirs.push_back({fd, '&', S(1, k + 1 < s.size() ? s[k + 1] : '1')}), i = k + 2; return true; }
        while (k < s.size() && s[k] == ' ') ++k;
        S to;
        for (bool in = false; k < s.size() && (in || !std::strchr(" \t&|<>)\n", s[k])); ++k) { if (s[k] == '"') in = !in; to += s[k]; }
        n.redirs.push_back({fd, how, to}), i = k;
        return true;
    }

    P unit() {
        gap();
        if (at() == '(') {
            ++i, ++depth;
            P n = node(Node::Group, seq());
            gap();
            if (at() == ')') ++i; else open = true;
            --depth;
            for (space(); i < s.size() && redirect(*n); space()) {}
            return n;
        }
        if (word("if")) return branch();
        if (const auto keep = i; word("for")) { if (P n = repeat()) return n; i = keep; }
        P n = node(Node::Simple);
        const auto from = i;
        for (bool in = false; i < s.size(); ++i) {
            const char c = s[i];
            if (c == '\n') break;
            if (c == '"') in = !in;
            else if (!in) {
                if (c == '^') { if (++i < s.size()) n->text += s[i]; continue; }
                if (c == '&' || c == '|' || (c == ')' && depth)) break;
                if (redirect(*n)) { --i; continue; }
            }
            n->text += c;
        }
        n->raw = s.substr(from, i - from);
        n->text = n->text.substr(0, n->text.find_last_not_of('\r') + 1);
        return n;
    }

    S token() {
        space();
        S r;
        for (bool in = false; i < s.size() && (in || !std::strchr(" \t()\n", s[i])); ++i) { if (s[i] == '"') in = !in; else if (!in && s[i] == '=' && at(1) == '=') break; r += s[i]; }
        return r;
    }

    P branch() {
        P n = node(Node::If);
        while (word("/i")) n->any = true;
        if (word("not")) n->no = true;
        while (word("/i")) n->any = true;
        if (word("exist")) n->test = "exist", n->set = {token()};
        else if (word("defined")) n->test = "defined", n->set = {token()};
        else if (word("errorlevel")) n->test = "errorlevel", n->set = {token()};
        else {
            n->set.push_back(token()), space();
            if (at() == '=' && at(1) == '=') i += 2, n->test = "==";
            else n->test = lower(token());
            n->set.push_back(token());
        }
        gap();
        if (at() == '(') n->a = unit(); else n->a = seq();
        const auto keep = i;
        gap();
        if (word("else")) { gap(); n->b = at() == '(' ? unit() : word("if") ? branch() : seq(); }
        else i = keep;
        return n;
    }

    P repeat() {
        P n = node(Node::For);
        for (space(); at() == '/'; space()) {
            n->loop = char(std::tolower(at(1))), i += 2, space();
            if (n->loop == 'f' && at() == '"') { const auto e = s.find('"', i + 1); if (e == S::npos) return {}; n->options = s.substr(i + 1, e - i - 1), i = e + 1; }
            else if (n->loop == 'r' && at() != '%') n->options = token();
        }
        while (at() == '%') ++i;
        if (s[i - 1] != '%' || !std::isalpha(static_cast<unsigned char>(at()))) return {};
        n->letter = s[i++];
        if (!word("in")) return {};
        space();
        if (at() != '(') return {};
        const auto e = s.find(')', i);
        if (e == S::npos) { open = true; return n; }
        n->test = trim(s.substr(i + 1, e - i - 1)), i = e + 1;
        if (!word("do")) return {};
        gap(), n->a = seq();
        return n;
    }
};

static void run(Node &n);
static int batchFile(const S &file, V argv);

static int enter(const S &file, V argv, const S &label) {
    Batch b{file, {}, std::move(argv), 0, {}, batch};
    std::ifstream in(file);
    for (S l; std::getline(in, l);) { if (!l.empty() && l.back() == '\r') l.pop_back(); b.lines.push_back(l); }
    if (b.lines.size() && b.lines[0].starts_with("\xef\xbb\xbf")) b.lines[0].erase(0, 3);
    batch = &b;
    const auto jump = [&](const S &l) {
        if (same(l, ":eof")) return b.at = b.lines.size(), true;
        for (std::size_t i = 0; i < b.lines.size(); ++i) if (const S t = trim(b.lines[i]); t.starts_with(':') && same(t.substr(1, t.find_first_of(" \t", 1) - 1), l)) return b.at = i + 1, true;
        fail("The system cannot find the batch label specified - " + l);
        return false;
    };
    if (!label.empty() && !jump(label)) { batch = b.up; return code; }
    while (b.at < b.lines.size() && !quitting) {
        S t = b.lines[b.at++];
        if (trim(t).starts_with(':')) continue;
        for (;;) {
            const S x = expand(t);
            Parser p{x};
            P n = p.seq();
            if (p.open && b.at < b.lines.size()) { t += "\n" + b.lines[b.at++]; continue; }
            if (echoing && !trim(t).starts_with('@') && !trim(t).empty()) say("\n{}>{}\n", shown(here()), trim(x));
            last.clear();
            run(*n);
            break;
        }
        if (!last.empty()) { const S l = last; last.clear(); if (!jump(l)) break; }
        if (stopped) { stopped = 0; cook(false); if (sure("Terminate batch job (Y/N)? ")) { b.at = b.lines.size(); for (Batch *q = b.up; q; q = q->up) q->at = q->lines.size(); } }
    }
    while (!b.saved.empty()) { clearenv(); for (const auto &e : b.saved.back()) putenv(strdup(e.c_str())); b.saved.pop_back(); }
    batch = b.up;
    return code;
}

static int batchFile(const S &file, V argv) {
    const bool was = echoing;
    enter(file, std::move(argv), {});
    if (!batch) echoing = true; else echoing = was && echoing;
    return code;
}

static const std::map<S, S> &programs() {
    static const std::map<S, S> m{{"notepad", "heptane-notepad"}, {"calc", "heptane-calc"}, {"mspaint", "heptane-paint"}, {"taskmgr", "heptane-taskmgr"}, {"wmplayer", "heptane-player"}, {"write", "libreoffice --writer"}, {"wordpad", "libreoffice --writer"}, {"winword", "libreoffice --writer"}, {"excel", "libreoffice --calc"}, {"powerpnt", "libreoffice --impress"}, {"iexplore", "firefox"}, {"edit", "nano"}, {"powershell", "bash"}};
    return m;
}

static bool windowed(const S &program) {
    static const std::vector<S> l = [] {
        std::vector<S> r{"xdg-open"};
        for (const char *d : {"/usr/share/applications", "/usr/share/heptane/data/applications"}) {
            std::error_code e;
            for (const auto &f : fs::directory_iterator(d, e)) {
                if (f.path().extension() != ".desktop") continue;
                std::ifstream in(f.path());
                S exec;
                bool term = false;
                for (S t; std::getline(in, t) && !t.starts_with("[Desktop Action");) { if (t.starts_with("Exec=") && exec.empty()) exec = t.substr(5, t.find(' ') - 5); if (t == "Terminal=true") term = true; }
                if (!term && !exec.empty()) r.push_back(fs::path(exec).filename().string());
            }
        }
        std::ranges::sort(r);
        return r;
    }();
    return std::ranges::binary_search(l, fs::path(program).filename().string());
}

static S safe(const S &s) { S r = "'"; for (char c : s) r += c == '\'' ? S("'\\''") : S(1, c); return r + "'"; }

static S native(const S &text) {
    S r;
    std::size_t i = 0;
    while (i < text.size()) {
        if (std::isspace(static_cast<unsigned char>(text[i]))) { r += text[i++]; continue; }
        const auto from = i;
        for (bool in = false; i < text.size() && (in || !std::isspace(static_cast<unsigned char>(text[i]))); ++i) if (text[i] == '"') in = !in;
        const S w = text.substr(from, i - from), b = bare(w);
        const bool drive = b.size() > 2 && std::isalpha(static_cast<unsigned char>(b[0])) && b[1] == ':' && b[2] == '\\';
        struct stat st;
        if (drive || (b.find('\\') != S::npos && !lstat(real(b).c_str(), &st))) r += safe(real(b));
        else r += w;
    }
    return r;
}

static int external(const S &text) {
    static const V bash{"export", "alias", "unalias", "source", ".", "[", "[[", "test", "true", "false", "for", "while", "until", "case", "function", "{", "let", "declare", "printf", "ulimit", "umask", "eval", "jobs", "history", "read", "trap", "unset", "command", "builtin", "hash", "exec", "((", "!"};
    const V w = words(text);
    if (w.empty()) return code;
    const S first = bare(w[0]);
    if (first == "export" && w.size() > 1) { for (std::size_t i = 1; i < w.size(); ++i) if (const auto e = w[i].find('='); e != S::npos) setenv(w[i].substr(0, e).c_str(), bare(w[i].substr(e + 1)).c_str(), 1); return code = 0; }
    if (std::ranges::find(bash, first) != bash.end() || (first.find('=') != S::npos && first[0] != '=') || first[0] == '$' || first[0] == '(') return caption(text), shell(native(text));
    S name = first;
    if (lower(name).ends_with(".exe") && found(real(name)).empty()) name.resize(name.size() - 4);
    const bool path = name.find_first_of("\\/:") != S::npos;
    const S file = path ? real(name) : name;
    for (const S ext : {"", ".bat", ".cmd"}) {
        const S f = path ? real(name + ext) : fit(name + ext), e = lower(fs::path(f).extension().string());
        if ((e == ".bat" || e == ".cmd") && fs::is_regular_file(f)) return batchFile(f, w);
    }
    S program = path ? found(file) : found(name);
    if (program.empty() && !path) program = found(lower(name));
    if (program.empty() && !path) if (const auto m = programs().find(lower(name)); m != programs().end()) {
        const V p = words(m->second);
        S t = m->second;
        for (std::size_t i = 1; i < w.size(); ++i) t += " " + w[i];
        return p[0] == "nano" || p[0] == "bash" ? shell(t) : (caption(), spawn({"/bin/bash", "-c", "exec " + native(t)}, false));
    }
    if (program.empty()) {
        struct stat st;
        const S f = path ? file : fit(name);
        if (!stat(f.c_str(), &st) && (S_ISREG(st.st_mode) || path)) return S_ISDIR(st.st_mode) ? fail("'" + first + "' is not recognized as an internal or external command,\noperable program or batch file.", 9009) : spawn({"gdbus", "call", "--session", "--dest", "org.heptane.Shell", "--object-path", "/Shell", "--method", "org.heptane.Shell.Open", fs::absolute(f).string()}, false);
        return fail("'" + first + "' is not recognized as an internal or external command,\noperable program or batch file.", 9009);
    }
    const auto skip = text.find(w[0]) + w[0].size();
    const S whole = (name == first ? w[0].find('\\') != S::npos ? safe(program) : w[0] : safe(name)) + native(text.substr(skip));
    if (windowed(program) && tty && !child) return spawn({"/bin/bash", "-c", "exec " + whole}, false);
    caption(text);
    shell(whole);
    caption();
    return code;
}

static std::pair<S, S> cut(const S &text) {
    const S t = trim(text);
    std::size_t i = 0;
    while (i < t.size() && std::isalpha(static_cast<unsigned char>(t[i]))) ++i;
    const S name = lower(t.substr(0, i));
    if (i < t.size() && !std::strchr(" \t\\/.:=,;[(\"", t[i])) return {{}, t};
    return {name, t.substr(i)};
}

static long number(const S &s, std::size_t &i, int level = 0);
static long atom(const S &s, std::size_t &i) {
    while (i < s.size() && (std::isspace(static_cast<unsigned char>(s[i])) || s[i] == '"')) ++i;
    if (i >= s.size()) return 0;
    if (s[i] == '(') { const long v = number(s, ++i); while (i < s.size() && s[i] != ')') ++i; ++i; return v; }
    if (s[i] == '-') return -atom(s, ++i);
    if (s[i] == '~') return ~atom(s, ++i);
    if (s[i] == '!') return !atom(s, ++i);
    if (std::isdigit(static_cast<unsigned char>(s[i]))) { char *e; const long v = std::strtol(s.c_str() + i, &e, 0); i = std::size_t(e - s.c_str()); return v; }
    const auto from = i;
    while (i < s.size() && (std::isalnum(static_cast<unsigned char>(s[i])) || s[i] == '_')) ++i;
    if (i == from) return ++i, 0;
    const S name = s.substr(from, i - from);
    auto k = i;
    while (k < s.size() && s[k] == ' ') ++k;
    long v = std::strtol(var(name).c_str(), nullptr, 0);
    static const char ops[] = "+-*/%&^|";
    if (k < s.size() && s[k] == '=' && (k + 1 >= s.size() || s[k + 1] != '=')) v = number(s, i = k + 1), setvar(name, std::to_string(v));
    else if (k + 1 < s.size() && s[k + 1] == '=' && std::strchr(ops, s[k])) {
        const char o = s[k];
        const long r = number(s, i = k + 2);
        v = o == '+' ? v + r : o == '-' ? v - r : o == '*' ? v * r : o == '/' ? r ? v / r : 0 : o == '%' ? r ? v % r : 0 : o == '&' ? v & r : o == '^' ? v ^ r : v | r;
        setvar(name, std::to_string(v));
    }
    return v;
}
static long number(const S &s, std::size_t &i, int level) {
    static const std::vector<V> table{{","}, {"|"}, {"^"}, {"&"}, {"<<", ">>"}, {"+", "-"}, {"*", "/", "%"}};
    if (level == int(table.size())) return atom(s, i);
    long v = number(s, i, level + 1);
    for (;;) {
        while (i < s.size() && (s[i] == ' ' || s[i] == '"')) ++i;
        S op;
        for (const auto &o : table[std::size_t(level)]) if (s.compare(i, o.size(), o) == 0) op = o;
        if (op.empty()) return v;
        i += op.size();
        const long r = number(s, i, level + 1);
        v = op == "," ? r : op == "|" ? v | r : op == "^" ? v ^ r : op == "&" ? v & r : op == "<<" ? v << r : op == ">>" ? v >> r : op == "+" ? v + r : op == "-" ? v - r : op == "*" ? v * r : op == "/" ? r ? v / r : 0 : r ? v % r : 0;
    }
}

static int doSet(const S &tail) {
    S t = trim(tail);
    if (t.size() > 1 && t[0] == '/' && std::tolower(t[1]) == 'a') { std::size_t i = 0; const long v = number(t.substr(2), i); if (!batch) put(std::to_string(v)); return code = 0; }
    if (t.size() > 1 && t[0] == '/' && std::tolower(t[1]) == 'p') {
        t = trim(t.substr(2));
        if (t.starts_with('"') && t.ends_with('"') && t.size() > 1) t = t.substr(1, t.size() - 2);
        const auto e = t.find('=');
        if (e == S::npos) return fail("The syntax of the command is incorrect.");
        S p = t.substr(e + 1);
        if (const S v = line(p.size() > 1 && p[0] == '"' ? bare(p) : p); !v.empty()) setvar(t.substr(0, e), v); else return code = 1;
        return code = 0;
    }
    if (t.starts_with('"')) { const auto q = t.rfind('"'); t = q ? t.substr(1, q - 1) : t.substr(1); }
    else t = tail.substr(std::min(tail.find_first_not_of(" \t"), tail.size()));
    const auto e = t.find('=');
    if (e != S::npos && e) { setvar(t.substr(0, e), t.substr(e + 1)); return code = 0; }
    V l;
    for (char **p = environ; *p; ++p) if (same(SV(*p).substr(0, trim(t).size()), trim(t))) l.push_back(*p);
    if (trim(t).empty()) for (const char *n : {"APPDATA", "COMPUTERNAME", "ComSpec", "HOMEDRIVE", "HOMEPATH", "LOCALAPPDATA", "NUMBER_OF_PROCESSORS", "OS", "PROCESSOR_ARCHITECTURE", "SystemDrive", "SystemRoot", "TEMP", "TMP", "USERNAME", "USERPROFILE", "windir"}) l.push_back(S(n) + "=" + var(n));
    std::ranges::sort(l, [](const S &a, const S &b) { return lower(a) < lower(b); });
    for (const auto &x : l) say("{}\n", x);
    return l.empty() ? fail("Environment variable " + trim(t) + " not defined") : code = 0;
}

static int go(const S &to) {
    std::error_code e;
    const S was = here();
    fs::current_path(to, e);
    if (e) return fail(e == std::errc::permission_denied ? "Access is denied." : "The system cannot find the path specified.");
    setenv("OLDPWD", was.c_str(), 1), setenv("PWD", here().c_str(), 1);
    return code = 0;
}

static S prompt() {
    const S f = std::getenv("PROMPT") ? std::getenv("PROMPT") : "$P$G";
    S r;
    for (std::size_t i = 0; i < f.size(); ++i) {
        if (f[i] != '$' || i + 1 == f.size()) { r += f[i]; continue; }
        switch (std::tolower(f[++i])) {
        case 'p': r += shown(here()); break;
        case 'g': r += '>'; break;
        case 'l': r += '<'; break;
        case 'b': r += '|'; break;
        case 'q': r += '='; break;
        case 'a': r += '&'; break;
        case 'c': r += '('; break;
        case 'f': r += ')'; break;
        case 's': r += ' '; break;
        case 'n': r += shown(here())[0]; break;
        case 'd': r += var("DATE"); break;
        case 't': r += var("TIME"); break;
        case 'v': r += "Heptane"; break;
        case 'e': r += '\033'; break;
        case '_': r += '\n'; break;
        case '+': r += S(stack.size(), '+'); break;
        case '$': r += '$'; break;
        }
    }
    return r;
}

static S guess(const S &to) {
    if (to.find_first_of("*?") == S::npos) return real(to);
    const fs::path p(swap(bare(to), '\\', '/'));
    const S in = p.has_parent_path() ? real(p.parent_path().string()) : S(".");
    const bool top = rooted(in);
    std::error_code e;
    V l;
    for (const auto &f : fs::directory_iterator(in, e))
        if (const S n = f.path().filename().string(); f.is_directory(e) && n[0] != '.' && like(p.filename().string(), top ? label(n) : n)) l.push_back(f.path().string());
    std::ranges::sort(l);
    return l.empty() ? real(to) : l[0];
}

static bool internal(const S &name, const S &tail, const S &text) {
    const S t = trim(tail);
    if (name == "rem" || name.empty()) return !name.empty();
    if (t == "/?" && help(name)) { say("{}\n", help(name)); code = 0; return true; }
    if (name == "cd" || name == "chdir") {
        S to = t;
        if (same(to.substr(0, 2), "/d")) to = trim(to.substr(2));
        if (to.empty()) say("{}\n", shown(here())), code = 0;
        else if (to == "-") go(std::getenv("OLDPWD") ? std::getenv("OLDPWD") : ".");
        else go(guess(to));
    } else if (name == "echo") {
        const S s = tail.empty() ? S() : tail.substr(1);
        if (same(t, "on")) echoing = true;
        else if (same(t, "off")) echoing = false;
        else if (tail.empty() || (tail[0] == ' ' && t.empty())) say("ECHO is {}.\n", echoing ? "on" : "off");
        else say("{}\n", s);
    } else if (name == "exit") {
        const Args a = args(t);
        if (!a.rest.empty()) code = std::atoi(a.rest[0].c_str());
        if (a.has("b") && batch) batch->at = batch->lines.size(); else quitting = true;
    } else if (name == "set") doSet(tail);
    else if (name == "path") { if (t.empty() || t == ";") say("PATH={}\n", std::getenv("PATH") ? std::getenv("PATH") : ""); else setenv("PATH", (t[0] == '=' ? t.substr(1) : t).c_str(), 1); code = 0; }
    else if (name == "prompt") t.empty() ? unsetenv("PROMPT") : setenv("PROMPT", t.c_str(), 1), code = 0;
    else if (name == "title") title = t, caption();
    else if (name == "pushd") { if (t.empty()) for (auto i = stack.rbegin(); i != stack.rend(); ++i) say("{}\n", shown(i->string())); else { const S was = here(); if (!go(real(t))) stack.push_back(was); } }
    else if (name == "popd") { if (!stack.empty()) go(stack.back().string()), stack.pop_back(); }
    else if (name == "goto") last = t.starts_with(':') && !same(t, ":eof") ? t.substr(1) : t;
    else if (name == "shift") { if (batch && batch->argv.size() > 1) batch->argv.erase(batch->argv.begin() + 1); }
    else if (name == "setlocal") { if (batch) { V e; for (char **p = environ; *p; ++p) e.push_back(*p); batch->saved.push_back(e); } if (lower(t).find("enabledelayedexpansion") != S::npos) delayed = true; }
    else if (name == "endlocal") { if (batch && !batch->saved.empty()) { clearenv(); for (const auto &e : batch->saved.back()) putenv(strdup(e.c_str())); batch->saved.pop_back(); } delayed = false; }
    else if (name == "call") {
        if (t.starts_with(':') && batch) { V w = words(t); const S l = w[0].substr(1); w[0] = batch->argv[0]; enter(batch->file, w, l); }
        else { const S x = expand(t); Parser p{x}; run(*p.seq()); }
    } else if (name == "doskey") {
        if (const auto e = t.find('='); e != S::npos) macros[lower(trim(t.substr(0, e)))] = t.substr(e + 1);
        else if (same(t.substr(0, 2), "/h")) for (const auto &h : history) say("{}\n", h);
        else for (const auto &[k, v] : macros) say("{}={}\n", k, v);
    } else if (name == "cmd") {
        const V w = words(t);
        V a{"/usr/lib/heptane/cmd"};
        a.insert(a.end(), w.begin(), w.end());
        spawn(a), caption();
    } else if (const Tool f = tool(name)) {
        static const V shared{"date", "time", "find", "sort", "hostname", "whoami", "ping", "more", "sleep", "comp"};
        if (std::ranges::find(shared, name) != shared.end()) {
            const V w = words(t);
            const bool ours = name == "ping" || w.empty() || w[0][0] == '/' || (name == "find" && w[0][0] == '"') || ((name == "date" || name == "time") && std::isdigit(static_cast<unsigned char>(w[0][0])));
            if (!ours) return false;
        }
        const V busy{"ping", "tracert", "xcopy", "tree", "sfc", "timeout", "pause", "findstr"};
        if (std::ranges::find(busy, name) != busy.end()) caption(trim(text)), f(tail), std::fflush(stdout), caption();
        else f(tail);
    } else return false;
    return true;
}

static void simple(Node &n) {
    S text = delayed ? expand(n.text, '!') : n.text;
    if (trim(text).empty()) return;
    auto [name, tail] = cut(text);
    if (const auto m = macros.find(name); m != macros.end() && !name.empty()) {
        S r = m->second;
        for (std::size_t i; (i = r.find("$*")) != S::npos;) r.replace(i, 2, trim(tail));
        Parser p{r};
        const auto keep = m->second;
        macros.erase(m);
        run(*p.seq());
        macros[name] = keep;
        return;
    }
    if (const S t = trim(text); t.size() == 2 && t[1] == ':' && std::isalpha(static_cast<unsigned char>(t[0]))) { go(real(t == "c:" || t == "C:" ? "C:\\" : t)); return; }
    if (!internal(name, tail, text)) {
        S raw = delayed ? text : n.raw;
        std::vector<Redir> none;
        if (!n.redirs.empty()) raw = text;
        external(trim(raw));
    }
}

struct Swap {
    std::vector<std::pair<int, int>> kept;
    bool ok = true;
    explicit Swap(const std::vector<Redir> &l) {
        std::fflush(stdout);
        for (const auto &r : l) {
            int f = -1;
            if (r.how == '&') f = dup(r.to[0] - '0');
            else {
                const S p = same(bare(r.to), "nul") ? S("/dev/null") : same(bare(r.to), "con") ? S("/dev/tty") : real(r.to);
                f = open(p.c_str(), (r.how == '<' ? O_RDONLY : O_WRONLY | O_CREAT | (r.how == 'a' ? O_APPEND : O_TRUNC)) | O_CLOEXEC, 0666);
            }
            if (f < 0) { fail(errno == EACCES ? "Access is denied." : r.how == '<' ? "The system cannot find the file specified." : "The system cannot find the path specified."), ok = false; return; }
            kept.emplace_back(r.fd, fcntl(r.fd, F_DUPFD_CLOEXEC, 10));
            dup2(f, r.fd), close(f);
        }
    }
    ~Swap() { std::fflush(stdout); for (auto i = kept.rbegin(); i != kept.rend(); ++i) dup2(i->second, i->first), close(i->second); }
};

static bool holds(const Node &n) {
    bool r = false;
    const S a = n.set.empty() ? S() : n.set[0], b = n.set.size() > 1 ? n.set[1] : S();
    if (n.test == "exist") {
        const S p = bare(a), mask = fs::path(swap(p, '\\', '/')).filename().string();
        if (mask.find_first_of("*?") != S::npos) {
            std::error_code e;
            const S d = fs::path(swap(p, '\\', '/')).parent_path().string();
            for (const auto &f : fs::directory_iterator(d.empty() ? S(".") : real(d), e)) r |= like(mask, f.path().filename().string());
        } else { struct stat st; r = !stat(real(p).c_str(), &st); }
    } else if (n.test == "defined") r = !var(a).empty();
    else if (n.test == "errorlevel") r = code >= std::atoi(a.c_str());
    else if (n.test == "==") r = n.any ? same(a, b) : a == b;
    else {
        char *x, *y;
        const long u = std::strtol(a.c_str(), &x, 0), v = std::strtol(b.c_str(), &y, 0);
        const int c = !a.empty() && !b.empty() && !*x && !*y ? (u > v) - (u < v) : n.any ? lower(a).compare(lower(b)) : a.compare(b);
        r = n.test == "equ" ? !c : n.test == "neq" ? c : n.test == "lss" ? c < 0 : n.test == "leq" ? c <= 0 : n.test == "gtr" ? c > 0 : n.test == "geq" && c >= 0;
    }
    return r != n.no;
}

static S fill(const S &s, char letter, const V &values) {
    S r;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%') {
            std::size_t k = i + 1;
            if (k < s.size() && s[k] == '~') { ++k; while (k + 1 < s.size() && std::isalpha(static_cast<unsigned char>(s[k])) && std::isalpha(static_cast<unsigned char>(s[k + 1]))) ++k; }
            if (k < s.size() && s[k] >= letter && std::size_t(s[k] - letter) < values.size()) {
                const S &v = values[std::size_t(s[k] - letter)];
                r += k == i + 1 ? v : describe(s.substr(i + 2, k - i - 2), v), i = k;
                continue;
            }
        }
        r += s[i];
    }
    return r;
}

static P copy(const Node &n, char letter, const V &v) {
    auto c = std::make_unique<Node>();
    c->kind = n.kind, c->no = n.no, c->any = n.any, c->loop = n.loop, c->letter = n.letter;
    c->text = fill(n.text, letter, v), c->raw = fill(n.raw, letter, v), c->test = fill(n.test, letter, v), c->options = fill(n.options, letter, v);
    for (const auto &s : n.set) c->set.push_back(fill(s, letter, v));
    for (const auto &r : n.redirs) c->redirs.push_back({r.fd, r.how, fill(r.to, letter, v)});
    if (n.a) c->a = copy(*n.a, letter, v);
    if (n.b) c->b = copy(*n.b, letter, v);
    return c;
}

static void walk(const fs::path &d, std::vector<fs::path> &l) {
    l.push_back(d);
    std::error_code e;
    std::vector<fs::path> in;
    for (const auto &f : fs::directory_iterator(d, e)) if (f.is_directory(e) && !f.is_symlink(e)) in.push_back(f.path());
    std::ranges::sort(in);
    for (const auto &f : in) walk(f, l);
}

static void loop(Node &n) {
    const auto each = [&](const V &v) { if (!stopped && !quitting && last.empty()) run(*copy(*n.a, n.letter, v)); };
    if (n.loop == 'l') {
        const V p = split(swap(n.test, ' ', ','), ',');
        V q;
        for (const auto &x : p) if (!x.empty()) q.push_back(x);
        if (q.size() < 3) return;
        const long a = std::atol(q[0].c_str()), s = std::atol(q[1].c_str()), b = std::atol(q[2].c_str());
        for (long i = a; s >= 0 ? i <= b : i >= b; i += s) { each({std::to_string(i)}); if (stopped || !last.empty()) break; }
        return;
    }
    if (n.loop == 'f') {
        S delims = " \t", tokens = "1", eol = ";";
        long skip = 0;
        bool back = false;
        S o = n.options;
        if (const auto i = lower(o).find("delims="); i != S::npos) { const S r = o.substr(i + 7); const auto e = lower(r).find(" tokens="); delims = r.substr(0, e); o = o.substr(0, i) + (e == S::npos ? S() : r.substr(e)); }
        for (const auto &w : words(o)) {
            if (same(w.substr(0, 7), "tokens=")) tokens = w.substr(7);
            else if (same(w.substr(0, 5), "skip=")) skip = std::atol(w.c_str() + 5);
            else if (same(w.substr(0, 4), "eol=")) eol = w.substr(4);
            else if (same(w, "usebackq")) back = true;
        }
        S all;
        const S t = n.test;
        const char q = t.empty() ? 0 : t[0];
        if ((q == '\'' && !back) || (q == '`' && back)) {
            std::fflush(stdout);
            int p[2];
            if (pipe(p)) return;
            if (const pid_t c = fork(); !c) { child = true, tty = false, dup2(p[1], 1), close(p[0]), close(p[1]); const S x = t.substr(1, t.size() - 2); Parser r{x}; run(*r.seq()); std::fflush(stdout); _exit(code); }
            else { close(p[1]); char b[4096]; for (ssize_t k; (k = read(p[0], b, sizeof b)) > 0;) all.append(b, std::size_t(k)); close(p[0]), waitpid(c, nullptr, 0); }
        } else if ((q == '"' && !back) || (q == '\'' && back)) all = t.substr(1, t.size() - 2);
        else for (const auto &f : words(t)) { std::ifstream in(real(f)); std::stringstream b; b << in.rdbuf(); all += b.str(); }
        std::vector<int> want;
        bool rest = tokens.ends_with('*');
        for (const auto &x : split(tokens, ',')) { const auto d = x.find('-'); const int a = std::atoi(x.c_str()); if (a > 0) for (int i = a; i <= (d == S::npos ? a : std::atoi(x.c_str() + d + 1)); ++i) want.push_back(i); }
        for (S l : split(all, '\n')) {
            if (!l.empty() && l.back() == '\r') l.pop_back();
            if (skip-- > 0 || l.empty() || (!eol.empty() && l[0] == eol[0])) continue;
            V got;
            int k = 0;
            std::size_t i = 0;
            while (i <= l.size()) {
                const auto a = delims.empty() ? i : l.find_first_not_of(delims, i);
                if (a == S::npos || a >= l.size()) break;
                if (rest && !want.empty() && k == want.back()) { got.push_back(l.substr(a)); break; }
                const auto e = delims.empty() ? l.size() : std::min(l.find_first_of(delims, a), l.size());
                if (std::ranges::find(want, ++k) != want.end()) got.push_back(l.substr(a, e - a));
                i = e + 1;
            }
            if (got.empty() && want.empty() && rest) got.push_back(l);
            if (got.empty()) continue;
            got.resize(want.size() + rest);
            each(got);
            if (stopped || !last.empty()) break;
        }
        return;
    }
    std::vector<fs::path> dirs{""};
    if (n.loop == 'r') dirs.clear(), walk(n.options.empty() ? fs::current_path() : fs::path(real(n.options)), dirs);
    for (const auto &d : dirs)
        for (const auto &w : words(swap(n.test, ',', ' '))) {
            const S b = swap(bare(w), '\\', '/');
            const fs::path p(b);
            const S mask = p.filename().string();
            if (mask.find_first_of("*?") == S::npos) { each({d.empty() ? w : shown((d / b).string())}); continue; }
            const S in = p.parent_path().string();
            V l;
            std::error_code e;
            const fs::path from = !d.empty() ? d : in.empty() ? fs::path(".") : fs::path(real(in));
            const bool top = rooted(from.string());
            for (const auto &f : fs::directory_iterator(from, e))
                if (const S raw = f.path().filename().string(), name = top ? label(raw) : raw; f.is_directory(e) == (n.loop == 'd') && name[0] != '.' && !(top && paths::quiet("/" + raw)) && like(mask, name)) l.push_back(!d.empty() ? shown((d / name).string()) : in.empty() ? name : swap(in, '/', '\\') + "\\" + name);
            std::ranges::sort(l, [](const S &a, const S &c) { return lower(a) < lower(c); });
            for (const auto &x : l) { each({x}); if (stopped || !last.empty()) return; }
        }
}

static void run(Node &n) {
    if (quitting || !last.empty() || stopped) return;
    switch (n.kind) {
    case Node::None: break;
    case Node::Simple: { Swap s(n.redirs); if (s.ok) simple(n); break; }
    case Node::Seq: run(*n.a), run(*n.b); break;
    case Node::And: run(*n.a); if (!code) run(*n.b); break;
    case Node::Or: run(*n.a); if (code) run(*n.b); break;
    case Node::Group: { Swap s(n.redirs); if (s.ok) run(*n.a); break; }
    case Node::If: if (holds(n)) run(*n.a); else if (n.b) run(*n.b); break;
    case Node::For: loop(n); break;
    case Node::Pipe: {
        std::fflush(stdout);
        int p[2];
        if (pipe(p)) break;
        pid_t g = 0, ids[2];
        for (int k = 0; k < 2; ++k) {
            ids[k] = fork();
            if (!ids[k]) {
                if (!child) { setpgid(0, g); if (tty && !k) tcsetpgrp(0, getpid()); }
                own(), child = true;
                dup2(p[!k], !k), close(p[0]), close(p[1]);
                run(k ? *n.b : *n.a);
                std::fflush(stdout);
                _exit(code);
            }
            if (!g) g = ids[0];
            if (!child) setpgid(ids[k], g);
        }
        close(p[0]), close(p[1]);
        int st = 0;
        waitpid(ids[0], nullptr, 0), waitpid(ids[1], &st, 0);
        if (tty && !child) tcsetpgrp(0, getpgrp()), cook(false);
        settle(st);
        break;
    }
    }
    std::fflush(stdout);
}

static bool foreign(const Node &n) {
    if (n.kind == Node::Simple) {
        const S t = trim(n.text);
        if (t.empty()) return true;
        const auto [name, tail] = cut(t);
        static const V own{"cd", "chdir", "echo", "exit", "set", "path", "prompt", "title", "pushd", "popd", "call", "doskey", "cmd", "rem", "export"};
        return !macros.contains(name) && !tool(name) && std::ranges::find(own, name) == own.end() && !(t.size() == 2 && t[1] == ':');
    }
    return n.kind != Node::If && n.kind != Node::For && n.kind != Node::Group && n.kind != Node::None && n.a && n.b && foreign(*n.a) && foreign(*n.b);
}

static void perform(S text) {
    for (;;) {
        const S x = expand(text);
        Parser p{x};
        P n = p.seq();
        if (p.open) { const S more = readline("More? "); if (stopped) return; text += "\n" + more; continue; }
        if (foreign(*n)) external(trim(x)); else run(*n);
        break;
    }
    std::fflush(stdout), std::fflush(stderr);
}

static S release() {
    utsname u;
    uname(&u);
    S name = "Ubuntu";
    std::ifstream in("/etc/heptane-base");
    std::getline(in, name);
    return std::format("{}, Linux {}", name, S(u.release).substr(0, S(u.release).find("-generic")));
}

int main(int argc, char **argv) {
    std::setlocale(LC_ALL, "");
    std::srand(unsigned(time(nullptr)));
    V a(argv + 1, argv + argc);
    bool stay = true;
    S first;
    for (std::size_t i = 0; i < a.size(); ++i) {
        const S f = lower(a[i]);
        if (f == "/c" || f == "/k" || f == "-c") {
            for (std::size_t k = i + 1; k < a.size(); ++k) first += (k > i + 1 ? " " : "") + a[k];
            stay = f == "/k";
            break;
        }
        if (f == "/q") echoing = false;
        else if (f == "/v:on") delayed = true;
        else if (f[0] != '/' || !access(a[i].c_str(), F_OK)) { first += (first.empty() ? "" : " ") + (a[i].find(' ') != S::npos ? "\"" + a[i] + "\"" : a[i]); }
    }
    tty = isatty(0) && isatty(1);
    if (tty) tcgetattr(0, &plain);
    for (int s : {SIGTTOU, SIGTTIN, SIGTSTP, SIGQUIT}) std::signal(s, SIG_IGN);
    struct sigaction sa{};
    sa.sa_handler = [](int) { stopped = 1; };
    sigaction(SIGINT, &sa, nullptr);
    if (tty) {
        if (const pid_t g = getpgrp(); g != getpid() && getsid(0) != getpid()) setpgid(0, 0), (void)g;
        tcsetpgrp(0, getpgrp());
        plain.c_lflag |= ICANON | ECHO | ISIG;
        plain.c_iflag |= ICRNL;
        cook(false);
    }
    if (first.empty() && tty) say("Heptane [Version " HEPTANE_VERSION "]\n{}\n", release());
    caption();
    if (!first.empty()) perform(first);
    if (first.empty() || stay)
        while (!quitting) {
            stopped = 0;
            if (!tty) {
                S l;
                char c;
                bool any = false;
                while (read(0, &c, 1) == 1) { any = true; if (c == '\n') break; l += c; }
                if (!any) break;
                perform(l);
                continue;
            }
            const S l = readline(echoing ? "\n" + prompt() : S());
            if (trim(l).empty()) continue;
            perform(l);
        }
    std::fflush(stdout);
    return code;
}

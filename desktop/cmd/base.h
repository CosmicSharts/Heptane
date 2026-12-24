#pragma once
#include <algorithm>
#include <cctype>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>
#include "../lib/paths.h"
#include <dirent.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <termios.h>
#include <unistd.h>

namespace fs = std::filesystem;
using S = std::string;
using SV = std::string_view;
using V = std::vector<S>;

inline int code = 0;
inline bool quitting = false, child = false, echoing = true;
inline volatile std::sig_atomic_t stopped = 0;
inline S title = "Command Prompt";
inline V history;

inline void put(SV s) { std::fwrite(s.data(), 1, s.size(), stdout); }
template <class... A> void say(std::format_string<A...> f, A &&...a) { put(std::format(f, std::forward<A>(a)...)); }
inline int fail(SV s, int n = 1) { std::fflush(stdout), std::fwrite(s.data(), 1, s.size(), stderr), std::fputc('\n', stderr); return code = n; }

inline S lower(S s) { for (auto &c : s) c = char(std::tolower(static_cast<unsigned char>(c))); return s; }
inline S upper(S s) { for (auto &c : s) c = char(std::toupper(static_cast<unsigned char>(c))); return s; }
inline bool same(SV a, SV b) { return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](unsigned char x, unsigned char y) { return std::tolower(x) == std::tolower(y); }); }
inline S trim(SV s) {
    const auto a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == s.npos ? S() : S(s.substr(a, b - a + 1));
}
inline S swap(S s, char a, char b) { std::replace(s.begin(), s.end(), a, b); return s; }
inline S bare(S s) { std::erase(s, '"'); return s; }
inline V split(const S &s, char at) { V v; std::stringstream in(s); for (S l; std::getline(in, l, at);) v.push_back(l); return v; }
S commas(std::uintmax_t n);

S home();
S real(S path);
S shown(const S &path);
bool like(SV mask, SV name);
S var(const S &name);
void setvar(const S &name, const S &value);
V words(SV text);
struct Args { V flags, rest; bool has(SV f) const; S value(SV f) const; };
Args args(SV text);
S when(time_t t, bool date = true, bool clock = true);
S take(const S &command);
S ask(const S &verb, const S &data = {});
bool sure(const S &question, bool *all = nullptr);
S line(const S &prompt);
S readline(const S &prompt);
bool rooted(const S &dir);
S label(const S &name);
S found(const S &program);
int spawn(const V &argv, bool wait = true);
int shell(const S &text);
void cook(bool raw);
void caption(const S &extra = {});
int columns();

using Tool = int (*)(const S &tail);
Tool tool(const S &name);
const char *help(const S &name);
void helpAll();

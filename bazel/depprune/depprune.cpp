// depprune: runs a Clang compile command, then turns Clang's Make-style
// dependency file into a Bazel `unused_inputs_list` (or filters an upstream
// `unused_inputs_list` for actions like BMI codegen that emit no depfile).
//
// Usage: depprune @<params> <compiler> <compiler args...>
//
// <params> is a Bazel multiline param file:
//   --depfile=<path>      dependency file Clang writes (-MF); deleted afterwards
//   --unused-from=<path>  existing unused-inputs list to intersect with candidates
//   --output=<path>       unused-inputs list to write (one exec path per line)
//   <candidate>...        exec paths that may be pruned (BMIs and headers)
//
// A candidate is reported unused only when the compile succeeded, the
// dependency file parsed (or upstream list read), and the candidate qualifies.
// Any failure to read or parse prunes nothing (fail-open).

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
// <shellapi.h> requires <windows.h> first.
#include <shellapi.h>
#else
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
#endif

#include "bazel/depprune/depfile.h"

namespace {

#ifdef _WIN32
constexpr bool kCaseInsensitivePaths = true;

std::wstring widen(std::string_view s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

std::string narrow(std::wstring_view s) {
    if (s.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n, nullptr, nullptr);
    return out;
}

FILE *open_file(const std::string &path, const wchar_t *mode) { return _wfopen(widen(path).c_str(), mode); }

void remove_file(const std::string &path) { _wremove(widen(path).c_str()); }

std::string current_dir() {
    DWORD n = GetCurrentDirectoryW(0, nullptr);
    if (n == 0) return {};
    std::wstring buf(n, L'\0');
    DWORD got = GetCurrentDirectoryW(n, buf.data());
    if (got == 0 || got >= n) return {};
    buf.resize(got);
    return narrow(buf);
}

// Quotes one argument so CommandLineToArgvW / the MSVC CRT parse it back verbatim.
void append_quoted(std::wstring &cmd, std::wstring_view arg) {
    if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring_view::npos) {
        cmd.append(arg);
        return;
    }
    cmd.push_back(L'"');
    for (size_t i = 0;; ++i) {
        size_t backslashes = 0;
        while (i < arg.size() && arg[i] == L'\\') {
            ++backslashes;
            ++i;
        }
        if (i == arg.size()) {
            cmd.append(backslashes * 2, L'\\');
            break;
        }
        if (arg[i] == L'"') {
            cmd.append(backslashes * 2 + 1, L'\\');
        } else {
            cmd.append(backslashes, L'\\');
        }
        cmd.push_back(arg[i]);
    }
    cmd.push_back(L'"');
}

int run_child(const std::vector<std::string> &argv) {
    std::wstring cmd;
    std::wstring exe = widen(argv[0]);
    for (wchar_t &c : exe) {
        if (c == L'/') c = L'\\';
    }
    for (size_t i = 0; i < argv.size(); ++i) {
        if (i != 0) cmd.push_back(L' ');
        if (i == 0) {
            append_quoted(cmd, exe);
        } else {
            std::wstring wide_arg = widen(argv[i]);
            append_quoted(cmd, wide_arg);
        }
    }
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    // Pass nullptr for lpApplicationName so CreateProcessW resolves PATH and
    // appends .exe automatically when argv[0] omits it.
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi)) {
        std::fprintf(stderr, "depprune: cannot start '%s' (error %lu)\n", argv[0].c_str(), GetLastError());
        return 127;
    }
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return static_cast<int>(code);
}
#else
constexpr bool kCaseInsensitivePaths = false;

FILE *open_file(const std::string &path, const char *mode) { return std::fopen(path.c_str(), mode); }

void remove_file(const std::string &path) { std::remove(path.c_str()); }

std::string current_dir() {
    size_t cap = 4096;
    while (cap <= 1048576) {
        std::string buf(cap, '\0');
        if (getcwd(buf.data(), buf.size()) != nullptr) {
            buf.resize(std::strlen(buf.c_str()));
            return buf;
        }
        if (errno != ERANGE) return {};
        cap *= 2;
    }
    return {};
}

int run_child(const std::vector<std::string> &argv) {
    std::vector<char *> cargv;
    cargv.reserve(argv.size() + 1);
    for (const std::string &a : argv) cargv.push_back(const_cast<char *>(a.c_str()));
    cargv.push_back(nullptr);
    pid_t pid = 0;
    int err = posix_spawnp(&pid, cargv[0], nullptr, nullptr, cargv.data(), environ);
    if (err != 0) {
        std::fprintf(stderr, "depprune: cannot start '%s': %s\n", argv[0].c_str(), std::strerror(err));
        return 127;
    }
    int status = 0;
    pid_t waited = 0;
    do {
        waited = waitpid(pid, &status, 0);
    } while (waited < 0 && errno == EINTR);
    if (waited < 0) {
        std::fprintf(stderr, "depprune: waitpid failed: %s\n", std::strerror(errno));
        return 1;
    }
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (WIFSIGNALED(status)) return 128 + WTERMSIG(status);
    return 1;
}
#endif

#ifdef _WIN32
#define DEPPRUNE_MODE(m) L##m
#else
#define DEPPRUNE_MODE(m) m
#endif

bool read_file(const std::string &path, std::string &out) {
    FILE *f = open_file(path, DEPPRUNE_MODE("rb"));
    if (f == nullptr) return false;
    char buf[65536];
    size_t n = 0;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
    bool ok = std::ferror(f) == 0;
    std::fclose(f);
    return ok;
}

bool write_lines(const std::string &path, const std::vector<std::string> &lines) {
    FILE *f = open_file(path, DEPPRUNE_MODE("wb"));
    if (f == nullptr) return false;
    for (const std::string &l : lines) {
        std::fwrite(l.data(), 1, l.size(), f);
        std::fputc('\n', f);
    }
    return std::fclose(f) == 0;
}

std::vector<std::string> read_param_lines(const std::string &path, bool &ok) {
    std::string text;
    ok = read_file(path, text);
    return depprune::split_nonempty_lines(text);
}

std::vector<std::string> get_args(int argc, char **argv) {
    std::vector<std::string> args;
#ifdef _WIN32
    (void) argc;
    (void) argv;
    int n = 0;
    LPWSTR *wargv = CommandLineToArgvW(GetCommandLineW(), &n);
    if (wargv != nullptr) {
        for (int i = 0; i < n; ++i) args.push_back(narrow(wargv[i]));
        LocalFree(wargv);
    }
#else
    for (int i = 0; i < argc; ++i) args.emplace_back(argv[i]);
#endif
    return args;
}

} // namespace

int main(int argc, char **argv) {
    std::vector<std::string> args = get_args(argc, argv);
    if (args.size() < 3 || args[1].empty() || args[1][0] != '@') {
        std::fprintf(stderr, "usage: depprune @<params> <compiler> <args...>\n");
        return 2;
    }
    bool params_ok = false;
    std::vector<std::string> params = read_param_lines(args[1].substr(1), params_ok);
    if (!params_ok) {
        std::fprintf(stderr, "depprune: cannot read %s\n", args[1].c_str());
        return 2;
    }
    std::string depfile;
    std::string unused_from;
    std::string output;
    std::vector<std::string> candidates;
    std::vector<std::pair<std::string, std::string>> keep_if_used;
    for (std::string &p : params) {
        if (depprune::starts_with(p, "--depfile=")) {
            depfile = p.substr(10);
        } else if (depprune::starts_with(p, "--unused-from=")) {
            unused_from = p.substr(14);
        } else if (depprune::starts_with(p, "--output=")) {
            output = p.substr(9);
        } else if (depprune::starts_with(p, "--keep-if-used=")) {
            std::string_view rest = std::string_view(p).substr(15);
            size_t eq = rest.find('=');
            if (eq != std::string_view::npos && eq > 0 && eq + 1 < rest.size()) {
                keep_if_used.emplace_back(std::string(rest.substr(0, eq)), std::string(rest.substr(eq + 1)));
            }
        } else {
            candidates.push_back(std::move(p));
        }
    }
    if (output.empty()) {
        std::fprintf(stderr, "depprune: missing --output=\n");
        return 2;
    }
    if (!depfile.empty()) remove_file(depfile);

    size_t child_start = 2;
    if (args.size() > 3 && args[2] == "--") {
        child_start = 3;
    }
    std::vector<std::string> child(args.begin() + static_cast<std::ptrdiff_t>(child_start), args.end());
    int rc = run_child(child);
    if (rc != 0) {
        if (!depfile.empty()) remove_file(depfile);
        return rc;
    }

    std::vector<std::string> unused;
    std::string cwd = depprune::normalize_path(current_dir(), {}, kCaseInsensitivePaths);
    if (!depfile.empty()) {
        std::string text;
        if (!read_file(depfile, text) ||
            !depprune::select_unused_from_depfile(text, cwd, kCaseInsensitivePaths, candidates, unused, keep_if_used)) {
            unused.clear();
            std::fprintf(stderr, "depprune: warning: unreadable dependency file %s; pruning nothing\n", depfile.c_str());
        }
        remove_file(depfile);
    } else if (!unused_from.empty()) {
        std::string text;
        if (read_file(unused_from, text)) {
            depprune::filter_unused_candidates(text, cwd, kCaseInsensitivePaths, candidates, unused);
        } else {
            std::fprintf(stderr, "depprune: warning: unreadable unused list %s; pruning nothing\n", unused_from.c_str());
        }
    }
    if (!write_lines(output, unused)) {
        std::fprintf(stderr, "depprune: cannot write %s\n", output.c_str());
        return 1;
    }
    return 0;
}

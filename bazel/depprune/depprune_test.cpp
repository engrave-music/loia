#include <cstdio>
#include <string>
#include <unordered_set>
#include <vector>

#include "bazel/depprune/depfile.h"

namespace {

int g_failures = 0;

void check(bool cond, const char *msg) {
    if (!cond) {
        std::fprintf(stderr, "FAIL: %s\n", msg);
        ++g_failures;
    }
}

void check_eq(const std::string &actual, const std::string &expected, const char *msg) {
    if (actual != expected) {
        std::fprintf(stderr, "FAIL: %s: got '%s', expected '%s'\n", msg, actual.c_str(), expected.c_str());
        ++g_failures;
    }
}

void check_vec_eq(const std::vector<std::string> &actual, const std::vector<std::string> &expected, const char *msg) {
    if (actual != expected) {
        std::fprintf(stderr, "FAIL: %s (size %zu vs %zu)\n", msg, actual.size(), expected.size());
        for (size_t i = 0; i < actual.size(); ++i) std::fprintf(stderr, "  actual[%zu] = '%s'\n", i, actual[i].c_str());
        for (size_t i = 0; i < expected.size(); ++i) std::fprintf(stderr, "  expect[%zu] = '%s'\n", i, expected[i].c_str());
        ++g_failures;
    }
}

void test_normalize_windows() {
    std::string cwd = depprune::normalize_path("E:\\_bazel\\execroot\\_main", {}, true);
    check_eq(cwd, "e:/_bazel/execroot/_main", "windows cwd");
    check_eq(depprune::normalize_path("E:\\_bazel\\execroot\\_main\\bazel-out\\opt\\bin\\a.pcm", cwd, true), "bazel-out/opt/bin/a.pcm",
             "strip windows cwd");
    check_eq(depprune::normalize_path("e:/_bazel/execroot/other/../_main/./bazel-out/a.pcm", cwd, true), "bazel-out/a.pcm",
             "resolve dotdot before cwd strip");
    check_eq(depprune::normalize_path("\\\\?\\E:\\_bazel\\execroot\\_main\\Foo\\Bar.h", cwd, true), "foo/bar.h",
             "extended length prefix + case fold");
    check_eq(depprune::normalize_path("C:\\..\\..\\Windows\\System32\\a.h", cwd, true), "c:/windows/system32/a.h",
             "dotdot does not pop windows drive");
    check_eq(depprune::normalize_path("bazel-out/bin/./dir/../x.pcm", cwd, true), "bazel-out/bin/x.pcm", "relative normalization");
}

void test_normalize_posix() {
    std::string cwd = depprune::normalize_path("/tmp/execroot/_main/", {}, false);
    check_eq(cwd, "/tmp/execroot/_main", "posix cwd");
    check_eq(depprune::normalize_path("/tmp/execroot/_main/bazel-out/Foo.pcm", cwd, false), "bazel-out/Foo.pcm", "posix preserves case");
    check_eq(depprune::normalize_path("/tmp/execroot/x/../_main/a/./b/../c.h", cwd, false), "a/c.h", "posix dotdot");
    check_eq(depprune::normalize_path("/../../usr/include/stdio.h", cwd, false), "/usr/include/stdio.h", "posix root dotdot");
    check_eq(depprune::normalize_path("/foo/bar.h", "/", false), "foo/bar.h", "posix root cwd");
}

void test_parse_windows_depfile() {
    std::string cwd = depprune::normalize_path("E:\\_bazel\\k4q\\execroot\\_main", {}, true);
    const char *dep = "E:\\_bazel\\k4q\\execroot\\_main\\bazel-out\\opt\\bin\\t.o: \\\r\n"
                      "  src/main.cpp \\\r\n"
                      "  E:\\_bazel\\k4q\\execroot\\_main\\bazel-out\\opt\\bin\\used.pcm \\\r\n"
                      "  C:\\Program\\ Files\\SDK\\inc\\hdr.h \\\r\n"
                      "  C:\\dir\\\\\\ leading_space.h \\\r\n"
                      "  inc/hash\\#1.h \\\r\n"
                      "  inc/dollar$$x.h\r\n";

    std::unordered_set<std::string> deps;
    check(depprune::parse_depfile(dep, cwd, true, deps), "parse windows depfile");
    check(deps.count("src/main.cpp") == 1, "src/main.cpp present");
    check(deps.count("bazel-out/opt/bin/used.pcm") == 1, "used.pcm stripped to exec path");
    check(deps.count("c:/program files/sdk/inc/hdr.h") == 1, "escaped space with drive colon");
    check(deps.count("c:/dir/ leading_space.h") == 1, "backslash before escaped space");
    check(deps.count("inc/hash#1.h") == 1, "escaped #");
    check(deps.count("inc/dollar$x.h") == 1, "escaped $$");
    check(deps.count("bazel-out/opt/bin/t.o") == 0, "target excluded");

    std::vector<std::string> candidates = {
        "bazel-out/opt/bin/used.pcm",
        "bazel-out/opt/bin/unused.pcm",
        "C:/Program Files/SDK/inc/hdr.h",
        "inc/unused.h",
    };
    std::vector<std::string> unused;
    check(depprune::select_unused_from_depfile(dep, cwd, true, candidates, unused), "select unused windows");
    check_vec_eq(unused, {"bazel-out/opt/bin/unused.pcm", "inc/unused.h"}, "windows unused list");
}

void test_parse_posix_multiple_targets_and_case() {
    std::string cwd = "/work/_main";
    const char *dep = "bazel-out/k8-opt/bin/a.o bazel-out/k8-opt/bin/a.pcm: \\\n"
                      "  /work/_main/a.cppm \\\n"
                      "  bazel-out/k8-opt/bin/Used.pcm \\\n"
                      "  dir/with\\ space\\:colon.h\n"
                      "\n"
                      "bazel-out/k8-opt/bin/Used.pcm:\n";

    std::vector<std::string> candidates = {
        "bazel-out/k8-opt/bin/Used.pcm",
        "bazel-out/k8-opt/bin/used.pcm",
        "dir/with space:colon.h",
    };
    std::vector<std::string> unused;
    check(depprune::select_unused_from_depfile(dep, cwd, false, candidates, unused), "select unused posix");
    // On POSIX (case-sensitive), "used.pcm" != "Used.pcm".
    check_vec_eq(unused, {"bazel-out/k8-opt/bin/used.pcm"}, "posix case sensitivity + multi target + phony target");
}

void test_fail_open_on_corrupt_depfile() {
    std::vector<std::string> candidates = {"a.pcm", "b.pcm"};
    std::vector<std::string> unused = {"stale"};

    check(!depprune::select_unused_from_depfile("", "", true, candidates, unused), "empty depfile fails open");
    check(unused.empty(), "empty depfile clears unused");

    check(!depprune::select_unused_from_depfile("garbage without target\nfoo.pcm\n", "", true, candidates, unused),
          "no-target depfile fails open");
    check(unused.empty(), "no-target depfile clears unused");

    check(!depprune::select_unused_from_depfile("foo.o:\n", "", true, candidates, unused), "zero-prereq depfile fails open");
    check(unused.empty(), "zero-prereq depfile clears unused");
}

void test_filter_unused_candidates() {
    std::string cwd = "e:/work";
    const char *upstream = "bazel-out/opt/bin/unused.pcm\r\n"
                           "headers/unused_hdr.h\r\n";
    std::vector<std::string> candidates = {
        "bazel-out/opt/bin/used.pcm",
        "bazel-out/opt/bin/unused.pcm",
    };
    std::vector<std::string> unused;
    depprune::filter_unused_candidates(upstream, cwd, true, candidates, unused);
    check_vec_eq(unused, {"bazel-out/opt/bin/unused.pcm"}, "filters out non-candidate headers");
}

void test_keep_if_used_pairing() {
    const char *dep = "a.o: src/main.cpp bazel-out/opt/bin/used.pcm\n";
    std::vector<std::string> candidates = {
        "bazel-out/opt/bin/used.pcm",
        "src/used.cppm",
        "bazel-out/opt/bin/unused.pcm",
        "src/unused.cppm",
    };
    std::vector<std::pair<std::string, std::string>> pairs = {
        {"bazel-out/opt/bin/used.pcm", "src/used.cppm"},
        {"bazel-out/opt/bin/unused.pcm", "src/unused.cppm"},
    };
    std::vector<std::string> unused;
    check(depprune::select_unused_from_depfile(dep, "", false, candidates, unused, pairs), "keep_if_used parse");
    check_vec_eq(unused, {"bazel-out/opt/bin/unused.pcm", "src/unused.cppm"}, "keeps paired source iff pcm used");
}

void test_windows_non_ascii_retained() {
    // Windows NTFS folds non-ASCII case variants ('\xC3\x89' É vs '\xC3\xA9' é),
    // which ASCII-only case folding cannot match; depprune must conservatively retain
    // non-ASCII candidates under case_insensitive=true.
    const std::string etage_upper = "inc/\xC3\x89tage.h";
    const std::string etage_lower = "inc/\xC3\xA9tage.h";
    const std::string dep = "a.o: src/main.cpp " + etage_lower + "\n";
    std::vector<std::string> candidates = {etage_upper, "inc/unused.h"};
    std::vector<std::string> unused;
    check(depprune::select_unused_from_depfile(dep, "", true, candidates, unused), "non-ascii windows parse");
    check_vec_eq(unused, {"inc/unused.h"}, "windows retains non-ascii candidate");

    // On POSIX (case-sensitive), exact byte matching applies.
    check(depprune::select_unused_from_depfile(dep, "", false, candidates, unused), "non-ascii posix parse");
    check_vec_eq(unused, {etage_upper, "inc/unused.h"}, "posix exact match for non-ascii");
}

} // namespace

int main() {
    test_normalize_windows();
    test_normalize_posix();
    test_parse_windows_depfile();
    test_parse_posix_multiple_targets_and_case();
    test_fail_open_on_corrupt_depfile();
    test_filter_unused_candidates();
    test_keep_if_used_pairing();
    test_windows_non_ascii_retained();
    if (g_failures == 0) {
        std::printf("ALL_DEPPRUNE_UNIT_TESTS_PASSED\n");
    }
    return g_failures == 0 ? 0 : 1;
}

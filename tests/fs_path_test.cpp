#if !defined(_WIN32)
#include <sys/stat.h>
#include <unistd.h>
#endif

#include <loia/macros/test.h>

import loia;
import loia.test;

namespace {

namespace lpath = loia::path;
namespace lfs = loia::fs;

struct TempDir {
    loia::String path;
    loia::String error;

    TempDir() {
        auto temp = lfs::temp_directory_path();
        if (!temp.is_ok()) {
            error = temp.error().message;
            return;
        }
        auto rng = loia::Xoshiro256::from_os().value_or(loia::Xoshiro256(reinterpret_cast<loia::uptr>(this)));
        for (int i = 0; i < 64; ++i) {
            const loia::String name = loia::format("loia-fs-test-{:08x}-{:08x}", rng.next_u32(), rng.next_u32());
            const loia::String candidate = lpath::join(*temp, name);
            auto created = lfs::create_directory(candidate);
            if (created.is_ok() && *created) {
                path = candidate;
                return;
            }
        }
        error = "failed to allocate temp test directory";
    }

    [[nodiscard]] bool ok() const noexcept { return !path.empty(); }

    ~TempDir() {
        if (!path.empty()) {
            loia::ignore = lfs::remove_all(path);
        }
    }

    TempDir(const TempDir &) = delete;
    TempDir &operator=(const TempDir &) = delete;
};

#if defined(_WIN32)

static_assert(loia::TriviallyRelocatable<lfs::WideString>);

loia::usize wide_cstr_len(const wchar_t *s) noexcept {
    loia::usize n = 0;
    while (s[n] != L'\0') ++n;
    return n;
}

bool wide_eq(const lfs::WideString &w, const wchar_t *expected) noexcept {
    const loia::usize n = wide_cstr_len(expected);
    if (w.size() != n || w.c_str()[n] != L'\0') return false;
    for (loia::usize i = 0; i < n; ++i) {
        if (w[i] != expected[i]) return false;
    }
    return true;
}

bool wide_starts_with(const lfs::WideString &w, const wchar_t *prefix) noexcept {
    const loia::usize n = wide_cstr_len(prefix);
    if (w.size() < n) return false;
    for (loia::usize i = 0; i < n; ++i) {
        if (w[i] != prefix[i]) return false;
    }
    return true;
}

bool wide_contains(const lfs::WideString &w, const wchar_t *needle) noexcept {
    const loia::usize len = w.size();
    const loia::usize nlen = wide_cstr_len(needle);
    if (nlen == 0) return true;
    if (nlen > len) return false;
    for (loia::usize i = 0; i + nlen <= len; ++i) {
        bool match = true;
        for (loia::usize j = 0; j < nlen; ++j) {
            if (w[i + j] != needle[j]) {
                match = false;
                break;
            }
        }
        if (match) return true;
    }
    return false;
}

#endif

TEST("LoiaPath/Utf8Validation") {
    CHECK(lpath::is_valid_utf8(""));
    CHECK(lpath::is_valid_utf8("ascii/path.txt"));
    CHECK(lpath::is_valid_utf8("caf\xC3\xA9-\xE9\x9F\xB3\xE6\xA5\xBD-\xF0\x9D\x84\x9E.dat"));
    CHECK(!lpath::is_valid_utf8("\x80"));             // stray continuation
    CHECK(!lpath::is_valid_utf8("\xC0\xAF"));         // overlong '/'
    CHECK(!lpath::is_valid_utf8("\xE0\x80\xAF"));     // overlong 3-byte
    CHECK(!lpath::is_valid_utf8("\xED\xA0\x80"));     // UTF-16 high surrogate
    CHECK(!lpath::is_valid_utf8("\xF0\x80\x80\xAF")); // overlong 4-byte
    CHECK(!lpath::is_valid_utf8("\xF4\x90\x80\x80")); // > U+10FFFF
    CHECK(!lpath::is_valid_utf8("\xE2\x82"));         // truncated 3-byte
    CHECK(!lpath::is_valid_utf8("\xF0\x9D\x84"));     // truncated 4-byte
}

TEST("LoiaPath/LexicalSlicesNormalizationAndJoin") {
    CHECK(lpath::filename("/a/b/file.mscx") == "file.mscx");
    CHECK(lpath::filename("/a/b/") == "");
    CHECK(lpath::filename("/") == "");
    CHECK(lpath::filename("file.mscx") == "file.mscx");
    CHECK(lpath::filename(".") == ".");
    CHECK(lpath::filename("..") == "..");
    CHECK(lpath::filename("") == "");

    CHECK(lpath::extension("a/b/score.tar.gz") == ".gz");
    CHECK(lpath::extension("a/b/.hidden") == "");
    CHECK(lpath::extension("a/b/.hidden.txt") == ".txt");
    CHECK(lpath::extension("a/b/.") == "");
    CHECK(lpath::extension("a/b/..") == "");
    CHECK(lpath::extension("a/b/") == "");
    CHECK(lpath::stem("a/b/score.tar.gz") == "score.tar");
    CHECK(lpath::stem("a/b/.hidden") == ".hidden");
    CHECK(lpath::stem("a/b/.hidden.txt") == ".hidden");
    CHECK(lpath::stem("a/b/") == "");

    CHECK(lpath::parent("/a/b/c") == "/a/b");
    CHECK(lpath::parent("/a/b/") == "/a/b");
    CHECK(lpath::parent("/a") == "/");
    CHECK(lpath::parent("/") == "/");
    CHECK(lpath::parent("a") == "");
    CHECK(lpath::parent("") == "");

    CHECK(lpath::lexically_normal("") == "");
    CHECK(lpath::lexically_normal(".") == ".");
    CHECK(lpath::lexically_normal("a/b/../c/./d/") == "a/c/d");
    CHECK(lpath::lexically_normal("a/..") == ".");
    CHECK(lpath::lexically_normal("a/../..") == "..");
    CHECK(lpath::lexically_normal("/../..") == "/");
    CHECK(lpath::lexically_normal("/a//b/./../c/") == "/a/c");

    CHECK(lpath::lexically_relative("/a/b/c", "/a/d") == "../b/c");
    CHECK(lpath::lexically_relative("/a/b", "/a/b") == ".");
    CHECK(lpath::lexically_relative("/a/b/c", "/a/b") == "c");
    CHECK(lpath::lexically_relative("/a/b", "a/b") == "");
    CHECK(lpath::lexically_relative("a", "../..") == "");

    CHECK(lpath::join("/a/b", "c") == "/a/b/c");
    CHECK(lpath::join("/a/b/", "c") == "/a/b/c");
    CHECK(lpath::join("/a/b", "") == "/a/b");
    CHECK(lpath::join("", "c") == "c");
    CHECK(lpath::join("a", "b", "c") == "a/b/c");

    const loia::Array<loia::StrView, 4> parts = {"/root", "sub", "", "leaf.txt"};
    CHECK(lpath::join(loia::Span<const loia::StrView>(parts)) == "/root/sub/leaf.txt");
    CHECK(lpath::join(loia::Span<const loia::StrView>{}) == "");
    const loia::Array<loia::StrView, 1> single = {"only"};
    CHECK(lpath::join(loia::Span<const loia::StrView>(single)) == "only");

#if defined(_WIN32)
    CHECK(lpath::to_generic("C:\\a\\b\\c") == "C:/a/b/c");
    CHECK(lpath::is_absolute("C:/foo"));
    CHECK(lpath::is_absolute("C:\\foo"));
    CHECK(lpath::is_absolute("//server/share"));
    CHECK(lpath::is_absolute("//server/share/file"));
    CHECK(!lpath::is_absolute("//server"));
    CHECK(!lpath::is_absolute("/foo"));
    CHECK(!lpath::is_absolute("C:foo"));

    CHECK(lpath::has_root_name("C:foo"));
    CHECK(lpath::has_root_name("//server/share/x"));
    CHECK(!lpath::has_root_name("/foo"));
    CHECK(lpath::has_root_directory("C:/foo"));
    CHECK(lpath::has_root_directory("/foo"));
    CHECK(!lpath::has_root_directory("C:foo"));

    CHECK(lpath::join("C:/a", "/b") == "C:/b");
    CHECK(lpath::join("C:", "foo") == "C:foo");
    CHECK(lpath::join("C:/a", "D:/b") == "D:/b");

    CHECK(lpath::parent("C:/a") == "C:/");
    CHECK(lpath::parent("C:/") == "C:/");
    CHECK(lpath::parent("C:a") == "C:");
    CHECK(lpath::parent("C:") == "C:");
    CHECK(lpath::parent("//server/share/a") == "//server/share/");
    CHECK(lpath::parent("//server/share/") == "//server/share/");
    CHECK(lpath::parent("//server/share") == "//server/share");
    CHECK(lpath::filename("C:/") == "");
    CHECK(lpath::filename("C:\\foo\\bar\\") == "");
    CHECK(lpath::filename("//server/share") == "");
    CHECK(lpath::filename("//server/share/") == "");

    CHECK(lpath::lexically_normal("C:\\a\\b\\..\\c\\") == "C:/a/c");
    CHECK(lpath::lexically_normal("C:\\..\\..") == "C:/");
    CHECK(lpath::lexically_normal("\\\\server\\share\\a\\..\\b") == "//server/share/b");
    CHECK(lpath::lexically_normal("\\\\server\\share\\..\\..") == "//server/share");
    CHECK(lpath::lexically_relative("//server/share/a/b", "//server/share") == "a/b");
    CHECK(lpath::lexically_relative("//server/share1/a", "//server/share2/a") == "");

    CHECK(lpath::equal("C:/Foo/Bar", "c:\\foo\\bar"));
    CHECK(lpath::equal("//SERVER/SHARE", "//server/share/"));
    CHECK(!lpath::equal("C:/Foo", "C:/Bar"));
    CHECK(lpath::is_prefix("C:/Foo", "c:/foo/bar/baz"));
    CHECK(!lpath::is_prefix("C:/Foo", "c:/foobar"));
    CHECK(lpath::is_prefix("//server/share", "//server/share/a/b"));
    CHECK(!lpath::is_prefix("//server/share", "//server/share2/a"));
#else
    CHECK(lpath::is_absolute("/foo"));
    CHECK(!lpath::is_absolute("foo"));
    CHECK(!lpath::has_root_name("/foo"));
    CHECK(lpath::has_root_directory("/foo"));
    CHECK(!lpath::has_root_directory("foo"));
    CHECK(lpath::equal("/foo/bar", "/foo//bar/"));
    CHECK(!lpath::equal("/Foo", "/foo"));
    CHECK(lpath::is_prefix("/foo", "/foo/bar"));
    CHECK(!lpath::is_prefix("/foo", "/foobar"));
#endif
}

#if defined(_WIN32)
TEST("LoiaFs/WindowsWideConversionsAndLongPaths") {
    // Default-constructed WideString is empty and safely NUL-terminated.
    {
        lfs::WideString empty_default;
        CHECK(empty_default.empty());
        CHECK(empty_default.size() == 0u);
        CHECK(empty_default.c_str()[0] == L'\0');
        CHECK(empty_default.data()[0] == L'\0');
        CHECK(empty_default.view().empty());
        CHECK(empty_default.begin() == empty_default.end());
    }

    const loia::String utf8 = "C:/dir/\xE9\x9F\xB3\xF0\x9D\x84\x9E/test.dat";
    auto w = lfs::to_wide(utf8);
    REQUIRE(w.is_ok(), "{}", w.error().message.c_str());
    REQUIRE(!w->empty());
    CHECK(w->back() == L't');
    CHECK((*w)[0] == L'C');
    CHECK(w->c_str()[w->size()] == L'\0');
    CHECK(static_cast<loia::usize>(w->end() - w->begin()) == w->size());

    auto back = lfs::from_wide(w->view());
    REQUIRE(back.is_ok(), "{}", back.error().message.c_str());
    CHECK(*back == utf8);

    auto back_z = lfs::from_wide_z(w->c_str());
    REQUIRE(back_z.is_ok(), "{}", back_z.error().message.c_str());
    CHECK(*back_z == utf8);

    // Empty and null handling.
    auto empty_w = lfs::to_wide("");
    REQUIRE(empty_w.is_ok());
    CHECK(empty_w->empty());
    CHECK(empty_w->size() == 0u);
    CHECK(empty_w->c_str()[0] == L'\0');
    auto empty_roundtrip = lfs::from_wide(empty_w->view());
    REQUIRE(empty_roundtrip.is_ok());
    CHECK(empty_roundtrip->empty());
    auto empty_back = lfs::from_wide_z(nullptr);
    REQUIRE(empty_back.is_ok());
    CHECK(empty_back->empty());

    // Embedded NUL and invalid UTF-8 rejected.
    auto nul_u8 = lfs::to_wide(loia::StrView("a\0b", 3));
    REQUIRE(nul_u8.is_err());
    CHECK(nul_u8.error().code == loia::IoErrorCode::InvalidInput);

    auto bad_u8 = lfs::to_wide("\xFF\xFE");
    REQUIRE(bad_u8.is_err());
    CHECK(bad_u8.error().code == loia::IoErrorCode::InvalidUtf8);

    const wchar_t embedded_nul[3] = {L'a', L'\0', L'b'};
    auto nul_wide = lfs::from_wide(loia::Span<const wchar_t>(embedded_nul, 3));
    REQUIRE(nul_wide.is_err());
    CHECK(nul_wide.error().code == loia::IoErrorCode::InvalidInput);

    // Unpaired UTF-16 surrogates rejected with InvalidUtf8.
    const wchar_t bad_high[4] = {L'a', static_cast<wchar_t>(0xD800), L'b', L'\0'};
    const wchar_t bad_low[4] = {L'a', static_cast<wchar_t>(0xDC00), L'b', L'\0'};
    auto r1 = lfs::from_wide(loia::Span<const wchar_t>(bad_high, 3));
    REQUIRE(r1.is_err());
    CHECK(r1.error().code == loia::IoErrorCode::InvalidUtf8);
    auto r2 = lfs::from_wide_z(bad_low);
    REQUIRE(r2.is_err());
    CHECK(r2.error().code == loia::IoErrorCode::InvalidUtf8);

    // Short path converts '/' -> '\\' without adding '\\?\\'.
    auto native_short = lfs::to_native_wide("C:/a/b/c.txt");
    REQUIRE(native_short.is_ok(), "{}", native_short.error().message.c_str());
    CHECK(wide_eq(*native_short, L"C:\\a\\b\\c.txt"));

    // 247 vs 248 code-unit boundary for extended-length '\\?\\' prefixing.
    const loia::String len247 = "C:/" + loia::String::repeated('a', 244);
    REQUIRE(len247.size() == 247u);
    auto native_247 = lfs::to_native_wide(len247);
    REQUIRE(native_247.is_ok(), "{}", native_247.error().message.c_str());
    CHECK(native_247->size() == 247u);
    CHECK(wide_starts_with(*native_247, L"C:\\"));
    CHECK(!wide_starts_with(*native_247, L"\\\\?\\"));

    const loia::String len248 = "C:/" + loia::String::repeated('a', 245);
    REQUIRE(len248.size() == 248u);
    auto native_248 = lfs::to_native_wide(len248);
    REQUIRE(native_248.is_ok(), "{}", native_248.error().message.c_str());
    CHECK(wide_starts_with(*native_248, L"\\\\?\\C:\\"));
    CHECK(native_248->size() == 252u);

    // to_native_wide normalizes long paths before adding \\?\ and preserves explicit device paths.
    const loia::String long_seg = loia::String::repeated('a', 130);
    const loia::String long_drive = "C:/" + long_seg + "/skip/../" + long_seg + "//file.txt";
    auto native_drive = lfs::to_native_wide(long_drive);
    REQUIRE(native_drive.is_ok(), "{}", native_drive.error().message.c_str());
    CHECK(wide_starts_with(*native_drive, L"\\\\?\\C:\\"));
    CHECK(!wide_contains(*native_drive, L".."));
    CHECK(!wide_contains(*native_drive, L"skip"));
    CHECK(!wide_contains(*native_drive, L"/"));

    const loia::String long_unc = "//server/share/" + long_seg + "/skip/../" + long_seg + "/file.txt";
    auto native_unc = lfs::to_native_wide(long_unc);
    REQUIRE(native_unc.is_ok(), "{}", native_unc.error().message.c_str());
    CHECK(wide_starts_with(*native_unc, L"\\\\?\\UNC\\server\\share\\"));
    CHECK(!wide_contains(*native_unc, L".."));
    CHECK(!wide_contains(*native_unc, L"skip"));

    const loia::String verbatim = R"(\\?\C:\keep\..\verbatim)";
    auto native_verbatim = lfs::to_native_wide(verbatim);
    REQUIRE(native_verbatim.is_ok(), "{}", native_verbatim.error().message.c_str());
    CHECK(wide_eq(*native_verbatim, L"\\\\?\\C:\\keep\\..\\verbatim"));

    const loia::String device = R"(\\.\NUL)";
    auto native_device = lfs::to_native_wide(device);
    REQUIRE(native_device.is_ok(), "{}", native_device.error().message.c_str());
    CHECK(wide_eq(*native_device, L"\\\\.\\NUL"));
}
#endif

TEST("LoiaFs/BufferedFileOwnership") {
    TempDir root;
    REQUIRE(root.ok(), "{}", root.error.c_str());
    auto path = lpath::join(root.path, "records.txt");
    REQUIRE(lfs::write_file_string(path, "first\nsecond").is_ok());
    auto file = lfs::File::open(path, lfs::OpenMode::Read);
    REQUIRE(file.is_ok());
    {
        auto borrowed = loia::io::buffered_ref(*file);
        auto line = borrowed.next_line();
        REQUIRE(line.is_ok());
        REQUIRE(line->has_value());
        CHECK(**line == "first");
    }
    REQUIRE(file->seek(0).is_ok());
    auto owned = loia::io::buffered(loia::move(*file));
    static_assert(loia::SameAs<decltype(owned), loia::io::FileReader>);
    CHECK(!file->is_open());
    REQUIRE(owned.next_line().is_ok());
    auto line = owned.next_line();
    REQUIRE(line.is_ok());
    REQUIRE(line->has_value());
    CHECK(**line == "second");
}

TEST("LoiaFs/FileAllModesSeekTellSyncCloseAndMove") {
    TempDir root;
    REQUIRE(root.ok(), "{}", root.error.c_str());
    const loia::String path = lpath::join(root.path, "stream.bin");

    // Default-constructed File is closed and rejects I/O cleanly.
    {
        lfs::File closed;
        CHECK(!closed.is_open());
        CHECK(!static_cast<bool>(closed));
        loia::Array<loia::u8, 4> buf{};
        CHECK(closed.read(buf).error().code == loia::IoErrorCode::InvalidInput);
        CHECK(closed.read_full(buf).error().code == loia::IoErrorCode::InvalidInput);
        CHECK(closed.write_all(buf).error().code == loia::IoErrorCode::InvalidInput);
        CHECK(closed.seek(0).error().code == loia::IoErrorCode::InvalidInput);
        CHECK(closed.tell().error().code == loia::IoErrorCode::InvalidInput);
        CHECK(closed.size().error().code == loia::IoErrorCode::InvalidInput);
        CHECK(closed.flush().error().code == loia::IoErrorCode::InvalidInput);
        CHECK(closed.sync_data().error().code == loia::IoErrorCode::InvalidInput);
        CHECK(closed.close().is_ok()); // idempotent
    }

    // CreateNew creates a fresh file; a second CreateNew fails with AlreadyExists.
    {
        auto f = lfs::File::open(path, lfs::OpenMode::CreateNew);
        REQUIRE(f.is_ok(), "{}", f.error().message.c_str());
        CHECK(f->is_open());
        CHECK(static_cast<bool>(*f));

        auto dup = lfs::File::open(path, lfs::OpenMode::CreateNew);
        REQUIRE(dup.is_err());
        CHECK(dup.error().code == loia::IoErrorCode::AlreadyExists);

        const loia::Array<loia::u8, 6> initial = {loia::u8{1}, loia::u8{2}, loia::u8{3}, loia::u8{4}, loia::u8{5}, loia::u8{6}};
        REQUIRE(f->write_all(initial).is_ok());
        CHECK(f->tell().value_or(0) == 6u);
        CHECK(f->size().value_or(0) == 6u);
        REQUIRE(f->seek(2).is_ok());
        CHECK(f->tell().value_or(0) == 2u);
        const loia::Array<loia::u8, 2> patch = {loia::u8{99}, loia::u8{100}};
        REQUIRE(f->write_all(patch).is_ok());
        REQUIRE(f->flush().is_ok());
        REQUIRE(f->sync_data().is_ok());

        // Move construction and move assignment transfer ownership cleanly.
        lfs::File moved_ctor = loia::move(*f);
        CHECK(!f->is_open());
        CHECK(moved_ctor.is_open());

        lfs::File moved_assign;
        moved_assign = loia::move(moved_ctor);
        CHECK(!moved_ctor.is_open());
        CHECK(moved_assign.is_open());

        REQUIRE(moved_assign.close().is_ok());
        CHECK(!moved_assign.is_open());
        REQUIRE(moved_assign.close().is_ok()); // idempotent
    }

    // WriteAppend appends without truncating existing bytes.
    {
        auto f = lfs::File::open(path, lfs::OpenMode::WriteAppend);
        REQUIRE(f.is_ok(), "{}", f.error().message.c_str());
        const loia::Array<loia::u8, 2> tail = {loia::u8{7}, loia::u8{8}};
        REQUIRE(f->write_all(tail).is_ok());
        CHECK(f->size().value_or(0) == 8u);
        REQUIRE(f->sync_data().is_ok());
        REQUIRE(f->close().is_ok());
    }

    // Read & read_full & size verify exact bytes after patch + append.
    {
        auto f = lfs::File::open(path, lfs::OpenMode::Read);
        REQUIRE(f.is_ok(), "{}", f.error().message.c_str());
        auto fsz = f->size();
        REQUIRE(fsz.is_ok(), "{}", fsz.error().message.c_str());
        CHECK(*fsz == 8u);

        loia::Array<loia::u8, 3> head{};
        auto n1 = f->read_full(head);
        REQUIRE(n1.is_ok(), "{}", n1.error().message.c_str());
        REQUIRE(*n1 == 3u);
        CHECK(head[0] == loia::u8{1});
        CHECK(head[1] == loia::u8{2});
        CHECK(head[2] == loia::u8{99});

        loia::Array<loia::u8, 10> rest{};
        auto n2 = f->read_full(rest);
        REQUIRE(n2.is_ok(), "{}", n2.error().message.c_str());
        REQUIRE(*n2 == 5u);
        CHECK(rest[0] == loia::u8{100});
        CHECK(rest[1] == loia::u8{5});
        CHECK(rest[2] == loia::u8{6});
        CHECK(rest[3] == loia::u8{7});
        CHECK(rest[4] == loia::u8{8});

        auto n3 = f->read_full(head);
        REQUIRE(n3.is_ok());
        CHECK(*n3 == 0u);

        // Single-read loop from beginning.
        REQUIRE(f->seek(0).is_ok());
        loia::Array<loia::u8, 3> buf{};
        loia::Vec<loia::u8> all;
        for (;;) {
            auto n = f->read(buf);
            REQUIRE(n.is_ok(), "{}", n.error().message.c_str());
            if (*n == 0) break;
            all.append_range(loia::Span<const loia::u8>(buf.data(), *n));
        }
        REQUIRE(all.size() == 8u);
        CHECK(all[0] == loia::u8{1});
        CHECK(all[2] == loia::u8{99});
        CHECK(all[7] == loia::u8{8});
    }

    // WriteTruncate overwrites from zero length.
    {
        auto f = lfs::File::open(path, lfs::OpenMode::WriteTruncate);
        REQUIRE(f.is_ok(), "{}", f.error().message.c_str());
        const loia::Array<loia::u8, 2> small = {loia::u8{42}, loia::u8{43}};
        REQUIRE(f->write_all(small).is_ok());
        CHECK(f->size().value_or(0) == 2u);
        REQUIRE(f->close().is_ok());
    }
    auto bytes = lfs::read_file_bytes(path);
    REQUIRE(bytes.is_ok(), "{}", bytes.error().message.c_str());
    REQUIRE(bytes->size() == 2u);
    CHECK((*bytes)[0] == loia::u8{42});
    CHECK((*bytes)[1] == loia::u8{43});

    // Missing file open fails with NotFound; NUL / empty path fails with InvalidInput.
    auto missing = lfs::File::open(lpath::join(root.path, "nope.bin"), lfs::OpenMode::Read);
    REQUIRE(missing.is_err());
    CHECK(missing.error().code == loia::IoErrorCode::NotFound);
    CHECK(lfs::File::open("", lfs::OpenMode::Read).error().code == loia::IoErrorCode::InvalidInput);
    CHECK(lfs::File::open(loia::StrView("a\0b", 3), lfs::OpenMode::Read).error().code == loia::IoErrorCode::InvalidInput);
}

TEST("LoiaFs/WholeFileHelpersMaxBytesAndAtomicWrite") {
    TempDir root;
    REQUIRE(root.ok(), "{}", root.error.c_str());
    const loia::String target = lpath::join(root.path, "atomic-\xC3\xA9.bin");

    // Atomic create of new file.
    const loia::String v1("first\0payload\xFF", 14);
    REQUIRE(lfs::write_file_atomic(target, v1.view().as_bytes()).is_ok());
    auto r1 = lfs::read_file_string(target);
    REQUIRE(r1.is_ok(), "{}", r1.error().message.c_str());
    CHECK(*r1 == v1);

#if !defined(_WIN32)
    // New POSIX atomic file is created with restrictive 0600 permissions.
    auto st_new = lfs::status(target);
    REQUIRE(st_new.is_ok());
    CHECK(st_new->perms == 0600u);
#endif

    // Atomic overwrite replaces existing file and leaves no stray temp files.
    const loia::String v2("second-version");
    REQUIRE(lfs::write_file_atomic(target, v2.view().as_bytes()).is_ok());
    auto r2 = lfs::read_file_string(target);
    REQUIRE(r2.is_ok(), "{}", r2.error().message.c_str());
    CHECK(*r2 == v2);

#if !defined(_WIN32)
    // Overwriting an existing regular file preserves its mode bits without widening.
    REQUIRE(::chmod(target.c_str(), 0640u) == 0);
    const loia::String v3("third-version-with-mode");
    REQUIRE(lfs::write_file_atomic(target, v3.view().as_bytes()).is_ok());
    auto st_preserved = lfs::status(target);
    REQUIRE(st_preserved.is_ok());
    CHECK(st_preserved->perms == 0640u);
    REQUIRE(lfs::write_file_atomic(target, v2.view().as_bytes()).is_ok());
#endif

    auto entries = lfs::list_directory(root.path);
    REQUIRE(entries.is_ok(), "{}", entries.error().message.c_str());
    CHECK(entries->size() == 1u);

    // max_bytes exact boundary succeeds; smaller limit fails with FileTooLarge.
    auto exact_str = lfs::read_file_string(target, v2.size());
    REQUIRE(exact_str.is_ok());
    CHECK(*exact_str == v2);
    auto over_str = lfs::read_file_string(target, v2.size() - 1);
    REQUIRE(over_str.is_err());
    CHECK(over_str.error().code == loia::IoErrorCode::FileTooLarge);

    auto exact_bytes = lfs::read_file_bytes(target, v2.size());
    REQUIRE(exact_bytes.is_ok());
    CHECK(exact_bytes->size() == v2.size());
    auto over_bytes = lfs::read_file_bytes(target, 0);
    REQUIRE(over_bytes.is_err());
    CHECK(over_bytes.error().code == loia::IoErrorCode::FileTooLarge);

    // Empty file with max_bytes == 0 succeeds.
    const loia::String empty_path = lpath::join(root.path, "empty.bin");
    REQUIRE(lfs::write_file_bytes(empty_path, {}).is_ok());
    auto empty_res = lfs::read_file_bytes(empty_path, 0);
    REQUIRE(empty_res.is_ok());
    CHECK(empty_res->empty());

    // Atomic write into nonexistent parent directory fails without leaving temp files.
    const loia::String bad_target = lpath::join(root.path, "missing_dir", "out.bin");
    auto bad_atomic = lfs::write_file_atomic(bad_target, v2.view().as_bytes());
    REQUIRE(bad_atomic.is_err());
    CHECK(bad_atomic.error().code == loia::IoErrorCode::NotFound);

    // Atomic write over an existing directory fails cleanly and leaves no stray temp files in parent.
    const loia::String existing_dir = lpath::join(root.path, "subdir");
    REQUIRE(lfs::create_directory(existing_dir).is_ok());
    auto over_dir = lfs::write_file_atomic(existing_dir, v2.view().as_bytes());
    REQUIRE(over_dir.is_err());
    auto entries_after_err = lfs::list_directory(root.path);
    REQUIRE(entries_after_err.is_ok(), "{}", entries_after_err.error().message.c_str());
    CHECK(entries_after_err->size() == 3u); // target + empty.bin + subdir (no stray temp file)

    // Atomic write to directory-like trailing slash fails with InvalidInput.
    auto bad_slash = lfs::write_file_atomic(root.path + "/", v2.view().as_bytes());
    REQUIRE(bad_slash.is_err());
    CHECK(bad_slash.error().code == loia::IoErrorCode::InvalidInput);
}

TEST("LoiaFs/UnicodeDirectoriesMetadataAndMutations") {
    TempDir root;
    REQUIRE(root.ok(), "{}", root.error.c_str());
    const loia::String sub = lpath::join(root.path, "dir-\xE9\x9F\xB3\xE6\xA5\xBD", "nested-\xF0\x9D\x84\x9E");
    auto created = lfs::create_directories(sub);
    REQUIRE(created.is_ok(), "{}", created.error().message.c_str());
    CHECK(*created);
    CHECK(lfs::is_directory(sub));
    CHECK(!lfs::is_regular_file(sub));

    auto is_empty = lfs::is_empty_directory(sub);
    REQUIRE(is_empty.is_ok());
    CHECK(*is_empty);

    // Second create_directory / create_directories returns false for existing directory.
    auto dup = lfs::create_directory(sub);
    REQUIRE(dup.is_ok(), "{}", dup.error().message.c_str());
    CHECK(!*dup);
    auto dup_rec = lfs::create_directories(sub);
    REQUIRE(dup_rec.is_ok(), "{}", dup_rec.error().message.c_str());
    CHECK(!*dup_rec);

    const loia::String file_path = lpath::join(sub, "data-\xC3\xA9-\xF0\x9F\x8E\xBC.bin");
    const loia::String payload("hello\0world\xFF", 12);
    REQUIRE(lfs::write_file_string(file_path, payload).is_ok());
    CHECK(lfs::exists(file_path));
    CHECK(lfs::is_regular_file(file_path));

    auto sz = lfs::file_size(file_path);
    REQUIRE(sz.is_ok(), "{}", sz.error().message.c_str());
    CHECK(*sz == payload.size());

    auto dir_sz = lfs::file_size(sub);
    REQUIRE(dir_sz.is_err());
    CHECK(dir_sz.error().code == loia::IoErrorCode::IsADirectory);

    // Missing status returns FileType::NotFound (not an error).
    auto missing = lfs::status(lpath::join(sub, "does-not-exist"));
    REQUIRE(missing.is_ok(), "{}", missing.error().message.c_str());
    CHECK(missing->type == lfs::FileType::NotFound);
    CHECK(!missing->exists());

    // create_directory / create_directories over regular file fails.
    auto over_file = lfs::create_directory(file_path);
    REQUIRE(over_file.is_err());
    CHECK(over_file.error().code == loia::IoErrorCode::AlreadyExists);

    auto mkdirs_over_file = lfs::create_directories(file_path);
    REQUIRE(mkdirs_over_file.is_err());
    CHECK(mkdirs_over_file.error().code == loia::IoErrorCode::AlreadyExists);

    auto mkdirs_under_file = lfs::create_directories(lpath::join(file_path, "child"));
    REQUIRE(mkdirs_under_file.is_err());
#if defined(_WIN32)
    CHECK(mkdirs_under_file.error().code == loia::IoErrorCode::AlreadyExists);
#else
    CHECK(mkdirs_under_file.error().code == loia::IoErrorCode::NotADirectory);
#endif

    // remove on non-empty directory fails with DirectoryNotEmpty.
    auto rm_nonempty = lfs::remove(sub);
    REQUIRE(rm_nonempty.is_err());
    CHECK(rm_nonempty.error().code == loia::IoErrorCode::DirectoryNotEmpty);

    // last_write_time_sec & available_space succeed.
    auto mtime = lfs::last_write_time_sec(file_path);
    REQUIRE(mtime.is_ok(), "{}", mtime.error().message.c_str());
    CHECK(*mtime > 1500000000);
    auto space_file = lfs::available_space(file_path);
    REQUIRE(space_file.is_ok(), "{}", space_file.error().message.c_str());
    CHECK(*space_file > 0u);
    auto space_dir = lfs::available_space(sub);
    REQUIRE(space_dir.is_ok(), "{}", space_dir.error().message.c_str());
    CHECK(*space_dir > 0u);

    // copy_file with overwrite=false rejects existing destination; overwrite=true succeeds.
    const loia::String copy_path = lpath::join(sub, "copy.bin");
    REQUIRE(lfs::copy_file(file_path, copy_path, false).is_ok());
    auto dup_copy = lfs::copy_file(file_path, copy_path, false);
    REQUIRE(dup_copy.is_err());
    CHECK(dup_copy.error().code == loia::IoErrorCode::AlreadyExists);
    REQUIRE(lfs::copy_file(file_path, copy_path, true).is_ok());

    // resize_file truncates and extends.
    REQUIRE(lfs::resize_file(copy_path, 5).is_ok());
    CHECK(lfs::file_size(copy_path).value_or(0) == 5u);
    REQUIRE(lfs::resize_file(copy_path, 32).is_ok());
    CHECK(lfs::file_size(copy_path).value_or(0) == 32u);

    // list_directory and is_empty_directory.
    auto non_empty = lfs::is_empty_directory(sub);
    REQUIRE(non_empty.is_ok());
    CHECK(!*non_empty);
    auto entries = lfs::list_directory(sub);
    REQUIRE(entries.is_ok(), "{}", entries.error().message.c_str());
    CHECK(entries->size() == 2u);
    for (const auto &entry : *entries) {
        CHECK(entry.symlink_type == lfs::FileType::Regular);
        CHECK(lpath::is_prefix(sub, entry.path));
    }

    // rename moves and overwrites an existing destination.
    const loia::String moved_path = lpath::join(sub, "moved.bin");
    REQUIRE(lfs::rename(copy_path, moved_path).is_ok());
    CHECK(!lfs::exists(copy_path));
    CHECK(lfs::is_regular_file(moved_path));

    const loia::String overwrite_src = lpath::join(sub, "replace_src.bin");
    REQUIRE(lfs::write_file_string(overwrite_src, "replacement-data").is_ok());
    REQUIRE(lfs::rename(overwrite_src, moved_path).is_ok());
    CHECK(!lfs::exists(overwrite_src));
    auto replaced_content = lfs::read_file_string(moved_path);
    REQUIRE(replaced_content.is_ok(), "{}", replaced_content.error().message.c_str());
    CHECK(*replaced_content == "replacement-data");

    // Read-only toggle & set_permissions_all.
    REQUIRE(lfs::set_read_only(moved_path, true).is_ok());
    auto ro_st = lfs::status(moved_path);
    REQUIRE(ro_st.is_ok());
    CHECK(!ro_st->is_writable_perm());
    REQUIRE(lfs::set_read_only(moved_path, false).is_ok());
    auto rw_st = lfs::status(moved_path);
    REQUIRE(rw_st.is_ok());
    CHECK(rw_st->is_writable_perm());
    REQUIRE(lfs::set_permissions_all(moved_path).is_ok());
    auto all_st = lfs::status(moved_path);
    REQUIRE(all_st.is_ok());
    CHECK(all_st->is_writable_perm());

    // remove returns true on existing, false on missing.
    auto removed = lfs::remove(moved_path);
    REQUIRE(removed.is_ok());
    CHECK(*removed);
    auto removed_again = lfs::remove(moved_path);
    REQUIRE(removed_again.is_ok());
    CHECK(!*removed_again);

    // remove_all on missing returns 0; on tree removes all entries.
    auto missing_rm = lfs::remove_all(lpath::join(root.path, "never-existed"));
    REQUIRE(missing_rm.is_ok());
    CHECK(*missing_rm == 0u);
    auto tree_rm = lfs::remove_all(lpath::join(root.path, "dir-\xE9\x9F\xB3\xE6\xA5\xBD"));
    REQUIRE(tree_rm.is_ok(), "{}", tree_rm.error().message.c_str());
    CHECK(*tree_rm == 3u); // outer dir + nested dir + 1 remaining file
    CHECK(!lfs::exists(sub));
}

TEST("LoiaFs/PathResolutionCurrentTempAbsoluteCanonicalRelative") {
    auto cwd = lfs::current_path();
    REQUIRE(cwd.is_ok(), "{}", cwd.error().message.c_str());
    CHECK(lpath::is_absolute(*cwd));
    CHECK(lfs::is_directory(*cwd));

    auto tmp = lfs::temp_directory_path();
    REQUIRE(tmp.is_ok(), "{}", tmp.error().message.c_str());
    CHECK(lpath::is_absolute(*tmp));
    CHECK(lfs::is_directory(*tmp));

    auto abs_rel = lfs::absolute("some/relative/file.txt");
    REQUIRE(abs_rel.is_ok(), "{}", abs_rel.error().message.c_str());
    CHECK(lpath::is_absolute(*abs_rel));

    TempDir root;
    REQUIRE(root.ok(), "{}", root.error.c_str());
    const loia::String sub = lpath::join(root.path, "alpha", "beta");
    REQUIRE(lfs::create_directories(sub).is_ok());

    auto canon_root = lfs::canonical(root.path);
    REQUIRE(canon_root.is_ok(), "{}", canon_root.error().message.c_str());
    CHECK(lpath::is_absolute(*canon_root));

    const loia::String messy = lpath::join(root.path, "alpha/./beta/../beta");
    auto canon_sub = lfs::canonical(messy);
    REQUIRE(canon_sub.is_ok(), "{}", canon_sub.error().message.c_str());
    CHECK(*canon_sub == lpath::join(*canon_root, "alpha", "beta"));

    auto canon_missing = lfs::canonical(lpath::join(root.path, "no-such-entry"));
    REQUIRE(canon_missing.is_err());
    CHECK(canon_missing.error().code == loia::IoErrorCode::NotFound);

    // Missing tail preserves normalized suffix over canonicalized existing prefix.
    const loia::String missing = lpath::join(root.path, "alpha/missing/../target.dat");
    auto weak = lfs::weakly_canonical(missing);
    REQUIRE(weak.is_ok(), "{}", weak.error().message.c_str());
    CHECK(*weak == lpath::join(*canon_root, "alpha", "target.dat"));

    auto rel = lfs::relative(missing, sub);
    REQUIRE(rel.is_ok(), "{}", rel.error().message.c_str());
    CHECK(*rel == "../target.dat");
}

TEST("LoiaFs/SymlinksAndRemoveAllDoesNotTraverseTarget") {
    TempDir root;
    REQUIRE(root.ok(), "{}", root.error.c_str());
    const loia::String target_dir = lpath::join(root.path, "real_dir");
    const loia::String sentinel = lpath::join(target_dir, "keep.txt");
    REQUIRE(lfs::create_directory(target_dir).is_ok());
    REQUIRE(lfs::write_file_string(sentinel, "precious").is_ok());

    const loia::String link_parent = lpath::join(root.path, "holder");
    REQUIRE(lfs::create_directory(link_parent).is_ok());
    const loia::String link_path = lpath::join(link_parent, "dir_link");

    auto linked = lfs::create_symlink(target_dir, link_path, true);
    if (linked.is_err()) {
        // Unprivileged Windows environments without Developer Mode may disallow symlink creation.
        SKIP("symlink creation unavailable: {}", linked.error().message.c_str());
    }

    CHECK(lfs::is_symlink(link_path));
    auto lst = lfs::symlink_status(link_path);
    REQUIRE(lst.is_ok());
    CHECK(lst->type == lfs::FileType::Symlink);
    auto fst = lfs::status(link_path);
    REQUIRE(fst.is_ok());
    CHECK(fst->type == lfs::FileType::Directory);

    auto target_read = lfs::read_symlink(link_path);
    REQUIRE(target_read.is_ok(), "{}", target_read.error().message.c_str());
    CHECK(!target_read->empty());

    // Trailing separator on directory symlink must still be recognized as a symlink and never descend into target_dir.
    const loia::String link_with_slash = link_path + "/";
    CHECK(lfs::is_symlink(link_with_slash));
    auto lst_slash = lfs::symlink_status(link_with_slash);
    REQUIRE(lst_slash.is_ok(), "{}", lst_slash.error().message.c_str());
    CHECK(lst_slash->type == lfs::FileType::Symlink);
    auto target_read_slash = lfs::read_symlink(link_with_slash);
    REQUIRE(target_read_slash.is_ok(), "{}", target_read_slash.error().message.c_str());

    auto removed_slash = lfs::remove_all(link_with_slash);
    REQUIRE(removed_slash.is_ok(), "{}", removed_slash.error().message.c_str());
    CHECK(*removed_slash == 1u);
    CHECK(!lfs::exists(link_path));
    CHECK(lfs::is_regular_file(sentinel));
    CHECK(lfs::read_file_string(sentinel).value_or(loia::String("")) == "precious");

    // Same invariant for direct remove(".../dir_link/") and remove_all on parent directory.
    REQUIRE(lfs::create_symlink(target_dir, link_path, true).is_ok());
    auto removed_single = lfs::remove(link_with_slash);
    REQUIRE(removed_single.is_ok(), "{}", removed_single.error().message.c_str());
    CHECK(*removed_single);
    CHECK(!lfs::exists(link_path));
    CHECK(lfs::is_regular_file(sentinel));

    REQUIRE(lfs::create_symlink(target_dir, link_path, true).is_ok());
    auto removed = lfs::remove_all(link_parent);
    REQUIRE(removed.is_ok(), "{}", removed.error().message.c_str());
    CHECK(!lfs::exists(link_parent));
    CHECK(lfs::is_regular_file(sentinel));
}

TEST("LoiaFs/WeaklyCanonicalResolvesSymlinkBeforeDotDot") {
    TempDir root;
    REQUIRE(root.ok(), "{}", root.error.c_str());
    const loia::String real_dir = lpath::join(root.path, "real");
    const loia::String real_sub = lpath::join(real_dir, "sub");
    REQUIRE(lfs::create_directories(real_sub).is_ok());
    const loia::String sibling = lpath::join(real_dir, "sibling.txt");
    REQUIRE(lfs::write_file_string(sibling, "ok").is_ok());

    const loia::String link_path = lpath::join(root.path, "link");
    auto linked = lfs::create_symlink(real_sub, link_path, true);
    if (linked.is_err()) {
        SKIP("symlink creation unavailable: {}", linked.error().message.c_str());
    }

    auto canon_real = lfs::canonical(real_dir);
    REQUIRE(canon_real.is_ok(), "{}", canon_real.error().message.c_str());

    auto missing = lfs::weakly_canonical(lpath::join(root.path, "link/../missing.txt"));
    REQUIRE(missing.is_ok(), "{}", missing.error().message.c_str());
    CHECK(*missing == lpath::join(*canon_real, "missing.txt"));

    auto existing = lfs::weakly_canonical(lpath::join(root.path, "link/../sibling.txt"));
    REQUIRE(existing.is_ok(), "{}", existing.error().message.c_str());
    CHECK(*existing == lpath::join(*canon_real, "sibling.txt"));
}

TEST("LoiaFs/CopyFileRejectsSelfCopyWithoutTruncating") {
    TempDir root;
    REQUIRE(root.ok(), "{}", root.error.c_str());
    const loia::String file = lpath::join(root.path, "original.txt");
    REQUIRE(lfs::write_file_string(file, "keep-intact").is_ok());

    auto self_copy = lfs::copy_file(file, file, true);
    CHECK(self_copy.is_err());
    auto content = lfs::read_file_string(file);
    REQUIRE(content.is_ok(), "{}", content.error().message.c_str());
    CHECK(*content == "keep-intact");

#if !defined(_WIN32)
    const loia::String hardlink = lpath::join(root.path, "hardlink.txt");
    REQUIRE(::link(file.c_str(), hardlink.c_str()) == 0);
    auto hardlink_copy = lfs::copy_file(file, hardlink, true);
    CHECK(hardlink_copy.is_err());
    auto after_hardlink = lfs::read_file_string(file);
    REQUIRE(after_hardlink.is_ok(), "{}", after_hardlink.error().message.c_str());
    CHECK(*after_hardlink == "keep-intact");
#endif
}

} // namespace

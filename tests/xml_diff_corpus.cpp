// Corpus differential verifier and parse throughput benchmark: loia.xml vs stock pugixml 1.15.
// Usage: xml_diff_corpus [--bench <iters>] <dir-or-file> [<dir-or-file> ...]

import loia.test_xml_diff;
import loia.sys;

namespace {

using loia::Duration;
using loia::f64;
using loia::Span;
using loia::SteadyClock;
using loia::String;
using loia::StrView;
using loia::TimePoint;
using loia::u32;
using loia::u64;
using loia::usize;
using loia::Vec;
using loia::XmlEncoding;

void collect_files(StrView path, Vec<String> &out) {
    if (!loia::fs::is_directory(path)) {
        out.push_back(String(path));
        return;
    }
    auto entries = loia::fs::list_directory(path);
    if (!entries) {
        loia::eprintln("warning: failed to list {}", path);
        return;
    }
    for (const auto &entry : *entries) {
        if (entry.symlink_type == loia::fs::FileType::Directory) {
            collect_files(entry.path.view(), out);
        } else if (entry.symlink_type == loia::fs::FileType::Regular) {
            out.push_back(entry.path);
        }
    }
}

u64 loia_parse_count(StrView data, u32 parse_flags) {
    loia::XmlDocument doc;
    if (!doc.load(data, parse_flags)) return 0;
    u64 count = 0;
    for (loia::XmlNode n = doc.first_child(); n;) {
        ++count;
        if (loia::XmlNode fc = n.first_child()) {
            n = fc;
        } else {
            while (n && !n.next_sibling()) n = n.parent();
            if (n) n = n.next_sibling();
        }
    }
    return count;
}

u64 loia_parse_inplace_count(Span<char> data, u32 parse_flags) {
    loia::XmlDocument doc;
    if (!doc.load_in_place(data, parse_flags)) return 0;
    u64 count = 0;
    for (loia::XmlNode n = doc.first_child(); n;) {
        ++count;
        if (loia::XmlNode fc = n.first_child()) {
            n = fc;
        } else {
            while (n && !n.next_sibling()) n = n.parent();
            if (n) n = n.next_sibling();
        }
    }
    return count;
}

} // namespace

int main(int argc, char **argv) {
    u32 bench_iters = 0;
    Vec<String> paths;

    for (int i = 1; i < argc; ++i) {
        const StrView arg(argv[i]);
        if (arg == "--bench" && i + 1 < argc) {
            const auto parsed = loia::from_chars<u32>(StrView(argv[++i]));
            if (!parsed) {
                loia::eprintln("invalid --bench iteration count");
                return 2;
            }
            bench_iters = *parsed;
        } else {
            collect_files(arg, paths);
        }
    }

    if (paths.empty()) {
        loia::eprintln("usage: xml_diff_corpus [--bench <iters>] <dir-or-file> [...]");
        return 2;
    }

    // Load all files into memory so diffing and benchmarking are deterministic and disk-free.
    struct CorpusFile {
        String path;
        String bytes;
    };

    Vec<CorpusFile> corpus;
    corpus.reserve(paths.size());
    u64 total_bytes = 0;
    for (const auto &p : paths) {
        auto data = loia::fs::read_file_string(p.view());
        if (!data) {
            loia::eprintln("failed to read {}", p.view());
            return 1;
        }
        total_bytes += data->size();
        corpus.push_back(CorpusFile{p, loia::move(*data)});
    }

    constexpr u32 kFormatFlags[] = {
        loia::xml_format::default_flags,
        loia::xml_format::raw | loia::xml_format::no_declaration,
    };
    constexpr XmlEncoding kFormatEncs[] = {XmlEncoding::Utf8, XmlEncoding::Utf8};

    constexpr u32 kCorpusParseFlags[] = {loia::xml_parse::default_flags, loia::xml_parse::full};

    // Pass 1: Differential check against stock pugixml 1.15.
    usize mismatches = 0;
    usize checks = 0;
    for (const auto &f : corpus) {
        for (u32 pflags : kCorpusParseFlags) {
            for (int inplace = 0; inplace < 2; ++inplace) {
                xml_diff::Config cfg;
                cfg.parse_flags = pflags;
                cfg.in_place = (inplace != 0);
                cfg.values = false;
                cfg.format_flags = Span<const u32>(kFormatFlags, 2);
                cfg.out_encodings = Span<const XmlEncoding>(kFormatEncs, 2);

                const String ours = xml_diff::loia_record(f.bytes.view(), cfg);
                const String theirs = xml_diff::oracle_record(f.bytes.view(), cfg);
                const String diff = xml_diff::first_difference(ours.view(), theirs.view());
                ++checks;
                if (!diff.empty()) {
                    ++mismatches;
                    if (mismatches <= 10) {
                        loia::eprintln("MISMATCH {} (flags={:#x}, inplace={}): {}", f.path.view(), pflags, inplace, diff.view());
                    }
                }
            }
        }
    }

    loia::println("diff: files={} bytes={} checks={} mismatches={}", corpus.size(), total_bytes, checks, mismatches);
    if (mismatches != 0) return 1;

    if (bench_iters > 0) {
        // Warmup
        for (const auto &f : corpus) {
            loia::ignore = loia_parse_count(f.bytes.view(), loia::xml_parse::full);
            loia::ignore = xml_oracle_parse_count(f.bytes.data(), f.bytes.size(), loia::xml_parse::full);
        }

        auto run_bench = [&](StrView label, u32 pflags) {
            // Buffer-copy load
            u64 loia_nodes = 0;
            const TimePoint t0 = SteadyClock::now();
            for (u32 it = 0; it < bench_iters; ++it) {
                for (const auto &f : corpus) loia_nodes += loia_parse_count(f.bytes.view(), pflags);
            }
            const Duration loia_dur = t0.elapsed();

            u64 pugi_nodes = 0;
            const TimePoint t1 = SteadyClock::now();
            for (u32 it = 0; it < bench_iters; ++it) {
                for (const auto &f : corpus) pugi_nodes += xml_oracle_parse_count(f.bytes.data(), f.bytes.size(), pflags);
            }
            const Duration pugi_dur = t1.elapsed();

            // Pre-cloned buffers for in-place benchmark
            const f64 total_mb = static_cast<f64>(total_bytes * bench_iters) / (1024.0 * 1024.0);
            const f64 loia_mbs = total_mb / loia_dur.as_s_f64();
            const f64 pugi_mbs = total_mb / pugi_dur.as_s_f64();

            loia::println("bench[{}] copy-load ({} iters, {:.2f} MB): loia={:.1f} MB/s ({:.2f} ms), pugi={:.1f} MB/s ({:.2f} ms), "
                          "ratio={:.3f}x, nodes={}/{}",
                          label, bench_iters, total_mb, loia_mbs, loia_dur.as_ms_f64(), pugi_mbs, pugi_dur.as_ms_f64(), loia_mbs / pugi_mbs,
                          loia_nodes, pugi_nodes);

            // In-place load (timed per-parse excluding buffer copy)
            Vec<String> scratch;
            scratch.reserve(corpus.size());
            for (const auto &f : corpus) scratch.push_back(f.bytes);

            u64 loia_ip_nodes = 0;
            loia::i64 loia_ip_ns = 0;
            for (u32 it = 0; it < bench_iters; ++it) {
                for (usize i = 0; i < corpus.size(); ++i) scratch[i] = corpus[i].bytes;
                const TimePoint ts = SteadyClock::now();
                for (usize i = 0; i < corpus.size(); ++i) {
                    loia_ip_nodes += loia_parse_inplace_count(Span<char>(scratch[i].data(), scratch[i].size()), pflags);
                }
                loia_ip_ns += ts.elapsed().as_ns();
            }

            u64 pugi_ip_nodes = 0;
            loia::i64 pugi_ip_ns = 0;
            for (u32 it = 0; it < bench_iters; ++it) {
                for (usize i = 0; i < corpus.size(); ++i) scratch[i] = corpus[i].bytes;
                const TimePoint ts = SteadyClock::now();
                for (usize i = 0; i < corpus.size(); ++i) {
                    pugi_ip_nodes += xml_oracle_parse_inplace_count(scratch[i].data(), scratch[i].size(), pflags);
                }
                pugi_ip_ns += ts.elapsed().as_ns();
            }

            const f64 loia_ip_s = static_cast<f64>(loia_ip_ns) * 1e-9;
            const f64 pugi_ip_s = static_cast<f64>(pugi_ip_ns) * 1e-9;
            const f64 loia_ip_mbs = total_mb / loia_ip_s;
            const f64 pugi_ip_mbs = total_mb / pugi_ip_s;

            loia::println("bench[{}] in-place  ({} iters, {:.2f} MB): loia={:.1f} MB/s ({:.2f} ms), pugi={:.1f} MB/s ({:.2f} ms), "
                          "ratio={:.3f}x, nodes={}/{}",
                          label, bench_iters, total_mb, loia_ip_mbs, loia_ip_s * 1e3, pugi_ip_mbs, pugi_ip_s * 1e3,
                          loia_ip_mbs / pugi_ip_mbs, loia_ip_nodes, pugi_ip_nodes);
        };

        run_bench("default", loia::xml_parse::default_flags);
        run_bench("full", loia::xml_parse::full);
    }

    return 0;
}

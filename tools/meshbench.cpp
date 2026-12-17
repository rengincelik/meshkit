// meshbench: bir STL dosyasi uzerinde yukleme, topoloji, istatistik ve dogrulama surelerini olcer.
//
//   meshbench <file.stl> [--runs N]     ayrintili rapor (varsayilan N = 5)
//   meshbench <file.stl> --row          yalnizca bir markdown tablo satiri
//   meshbench --header                  markdown tablo basligi
//
// Her calisma dosyayi bastan yukler. Ilk calisma dosya onbellegini isitir, bu yuzden medyan
// ve en kucuk deger raporlanir. Bellek (peak RSS) surecin zirvesidir: her dosya icin ayri
// bir surec calistirin (tools/bench.sh bunu yapar).
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "meshkit/analysis/statistics.hpp"
#include "meshkit/analysis/validation.hpp"
#include "meshkit/io/stl_importer.hpp"
#include "meshkit/mesh/topology.hpp"
#include "meshkit/version.hpp"

#if defined(__linux__) || defined(__APPLE__)
#include <sys/resource.h>
#endif

namespace {

using namespace meshkit;
using Clock = std::chrono::steady_clock;

double secondsSince(Clock::time_point t0) {
    return std::chrono::duration<double>(Clock::now() - t0).count();
}

struct Timing {
    double load = 0, topology = 0, statistics = 0, validation = 0;
    double total() const { return load + topology + statistics + validation; }
};

// Calismalar arasinda sonucun ayni kaldigini kontrol etmek icin: yanlis bir sonucu hizli
// hesaplamak bir kazanc degildir.
struct Fingerprint {
    std::size_t faces = 0, welded = 0, edges = 0;
    AnalysisStatus statistics = AnalysisStatus::NotRun, validation = AnalysisStatus::NotRun;
    double area = -1.0, volume = -1.0;   // -1: rapor edilmedi
    bool operator==(const Fingerprint&) const = default;
};

double metricOr(const AnalysisResult& r, const std::string& name, double fallback) {
    for (const auto& m : r.metrics)
        if (m.name == name) return m.value;
    return fallback;
}

const char* statusName(AnalysisStatus s) {
    switch (s) {
        case AnalysisStatus::NotRun: return "not run";
        case AnalysisStatus::Passed: return "passed";
        case AnalysisStatus::Warnings: return "warnings";
        case AnalysisStatus::Failed: return "failed";
        case AnalysisStatus::Cancelled: return "cancelled";
    }
    return "?";
}

bool runOnce(const std::filesystem::path& path, Timing& t, Fingerprint& fp, std::string& error) {
    auto t0 = Clock::now();
    auto mesh = loadStl(path);
    t.load = secondsSince(t0);
    if (!mesh) {
        error = mesh.error().message;
        return false;
    }

    t0 = Clock::now();
    auto topo = buildTopology(*mesh);
    t.topology = secondsSince(t0);
    if (!topo) {
        error = topo.error().message;
        return false;
    }

    AnalysisContext ctx{*mesh, *topo};

    t0 = Clock::now();
    auto stats = StatisticsAnalysis{}.run(ctx);
    t.statistics = secondsSince(t0);
    if (!stats) {
        error = stats.error().message;
        return false;
    }

    t0 = Clock::now();
    auto valid = ValidationAnalysis{}.run(ctx);
    t.validation = secondsSince(t0);
    if (!valid) {
        error = valid.error().message;
        return false;
    }

    fp.faces = mesh->faces.size();
    fp.welded = topo->weldedVertexCount();
    fp.edges = topo->edgeCount();
    fp.statistics = stats->status;
    fp.validation = valid->status;
    fp.area = metricOr(*stats, "surface_area", -1.0);
    fp.volume = metricOr(*stats, "signed_volume", -1.0);
    return true;
}

double median(std::vector<double> v) {
    std::sort(v.begin(), v.end());
    const std::size_t n = v.size();
    return n % 2 ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

double minOf(const std::vector<double>& v) { return *std::min_element(v.begin(), v.end()); }

std::optional<double> peakRssMiB() {
#if defined(__linux__)
    rusage u{};
    if (getrusage(RUSAGE_SELF, &u) != 0) return std::nullopt;
    return static_cast<double>(u.ru_maxrss) / 1024.0;            // KiB
#elif defined(__APPLE__)
    rusage u{};
    if (getrusage(RUSAGE_SELF, &u) != 0) return std::nullopt;
    return static_cast<double>(u.ru_maxrss) / (1024.0 * 1024.0);   // bayt
#else
    return std::nullopt;
#endif
}

std::string withThousands(std::size_t n) {
    std::string s = std::to_string(n);
    for (std::ptrdiff_t i = static_cast<std::ptrdiff_t>(s.size()) - 3; i > 0; i -= 3)
        s.insert(static_cast<std::size_t>(i), ",");
    return s;
}

std::string fixed(double v, int digits) {
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.*f", digits, v);
    return buf;
}

constexpr const char* kHeader =
    "| Mesh | Triangles | File | Load | Topology | Statistics | Validation | Total | Peak RSS |\n"
    "|---|---|---|---|---|---|---|---|---|";

void usage(std::ostream& os) {
    os << "usage: meshbench <file.stl> [--runs N] [--row]\n"
          "       meshbench --header\n";
}

} // namespace

int main(int argc, char** argv) {
    std::string input;
    std::size_t runs = 5;
    bool row = false;

    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--header") {
            std::cout << kHeader << "\n";
            return 0;
        }
        if (a == "--row") {
            row = true;
        } else if (a == "--runs") {
            if (i + 1 >= argc) {
                usage(std::cerr);
                return 2;
            }
            const std::string v = argv[++i];
            auto [p, ec] = std::from_chars(v.data(), v.data() + v.size(), runs);
            if (ec != std::errc{} || p != v.data() + v.size() || runs == 0) {
                std::cerr << "error: --runs needs a positive integer, got '" << v << "'\n";
                return 2;
            }
        } else if (a == "-h" || a == "--help") {
            usage(std::cout);
            return 0;
        } else if (!a.empty() && a[0] == '-') {
            std::cerr << "error: unknown option '" << a << "'\n";
            usage(std::cerr);
            return 2;
        } else if (input.empty()) {
            input = a;
        } else {
            std::cerr << "error: unexpected extra argument '" << a << "'\n";
            return 2;
        }
    }
    if (input.empty()) {
        usage(std::cerr);
        return 2;
    }

    std::vector<double> load, topology, statistics, validation, total;
    Fingerprint first;
    for (std::size_t r = 0; r < runs; ++r) {
        Timing t;
        Fingerprint fp;
        std::string error;
        if (!runOnce(input, t, fp, error)) {
            std::cerr << "error: " << error << "\n";
            return 2;
        }
        if (r == 0) {
            first = fp;
        } else if (!(fp == first)) {
            std::cerr << "error: run " << r + 1 << " produced a different result than run 1\n";
            return 2;
        }
        load.push_back(t.load);
        topology.push_back(t.topology);
        statistics.push_back(t.statistics);
        validation.push_back(t.validation);
        total.push_back(t.total());
    }

    std::error_code ec;
    const auto fileBytes = std::filesystem::file_size(input, ec);
    const double fileMiB = ec ? 0.0 : static_cast<double>(fileBytes) / (1024.0 * 1024.0);
    const auto rss = peakRssMiB();
    const std::string name = std::filesystem::path(input).stem().string();

    if (row) {
        std::cout << "| " << name << " | " << withThousands(first.faces) << " | " << fixed(fileMiB, 1)
                  << " MiB | " << fixed(median(load), 3) << " s | " << fixed(median(topology), 3)
                  << " s | " << fixed(median(statistics), 3) << " s | "
                  << fixed(median(validation), 3) << " s | " << fixed(median(total), 3) << " s | "
                  << (rss ? fixed(*rss, 0) + " MiB" : std::string("n/a")) << " |\n";
        return 0;
    }

    std::cout << "meshbench " << version() << "\n"
              << "file:         " << input << " (" << fixed(fileMiB, 1) << " MiB)\n"
              << "triangles:    " << withThousands(first.faces) << "\n"
              << "welded verts: " << withThousands(first.welded) << "\n"
              << "edges:        " << withThousands(first.edges) << "\n"
              << "statistics:   " << statusName(first.statistics) << "\n"
              << "validation:   " << statusName(first.validation) << "\n";
    if (first.area >= 0.0) std::cout << "surface area: " << fixed(first.area, 6) << "\n";
    if (first.volume >= 0.0) std::cout << "volume:       " << fixed(first.volume, 6) << "\n";
    std::cout << "\nruns: " << runs << " (median / min, seconds)\n";
    auto line = [](const char* label, const std::vector<double>& v) {
        std::cout << "  " << label << fixed(median(v), 4) << " / " << fixed(minOf(v), 4) << "\n";
    };
    line("load        ", load);
    line("topology    ", topology);
    line("statistics  ", statistics);
    line("validation  ", validation);
    line("total       ", total);
    if (rss) std::cout << "peak RSS: " << fixed(*rss, 0) << " MiB (whole process)\n";
    return 0;
}

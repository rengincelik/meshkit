#include "meshkit/cli/cli.hpp"

#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>
#include <memory>
#include <ostream>
#include <sstream>
#include <string_view>

#include "meshkit/analysis/statistics.hpp"
#include "meshkit/analysis/validation.hpp"
#include "meshkit/io/importer.hpp"
#include "meshkit/mesh/topology.hpp"
#include "meshkit/report/json_writer.hpp"
#include "meshkit/version.hpp"

namespace meshkit::cli {

namespace {

using Clock = std::chrono::steady_clock;

constexpr int kExitOk = 0;
constexpr int kExitProblemsFound = 1;
constexpr int kExitToolError = 2;

double msSince(Clock::time_point t0) {
    return std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
}

const char* severityLabel(Severity s) {
    switch (s) {
        case Severity::Info: return "info";
        case Severity::Warning: return "warning";
        case Severity::Error: return "error";
    }
    return "?";
}

const char* statusLabel(AnalysisStatus s) {
    switch (s) {
        case AnalysisStatus::NotRun: return "not run";
        case AnalysisStatus::Passed: return "passed";
        case AnalysisStatus::Warnings: return "warnings";
        case AnalysisStatus::Failed: return "FAILED";
        case AnalysisStatus::Cancelled: return "cancelled";
    }
    return "?";
}

struct Timings {
    double loadMs = 0.0;
    double topologyMs = 0.0;
    double analysesMs = 0.0;
};

std::string textReport(const Report& report, const Timings& t) {
    std::ostringstream os;
    os << std::setprecision(12);
    os << "file:   " << report.subject << "\n"
       << "units:  " << report.unitNote << "\n";
    for (const auto& r : report.results) {
        os << "\n[" << r.analysisName << "] " << statusLabel(r.status) << "\n";
        for (const auto& m : r.metrics) {
            os << "  " << m.name << " = " << m.value;
            if (!m.unit.empty() && m.unit != "count") os << " " << m.unit;
            os << "\n";
        }
        for (const auto& i : r.issues) {
            os << "  [" << severityLabel(i.severity) << "] " << i.code << ": " << i.message << "\n";
        }
    }
    os << "\ntiming: load " << t.loadMs << " ms, topology " << t.topologyMs << " ms, analyses "
       << t.analysesMs << " ms\n";
    return os.str();
}

Error argError(std::string msg) { return Error{ErrorCode::InvalidArgument, std::move(msg)}; }

// Yalnızca ondalık rakamlardan oluşan, taşmayan bir sayı. "-1", "+1", "1x", "" hata.
std::optional<std::size_t> parseCount(std::string_view s) {
    if (s.empty()) return std::nullopt;
    std::size_t value = 0;
    auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), value);
    if (ec != std::errc{} || ptr != s.data() + s.size()) return std::nullopt;
    if (s.front() == '+' || s.front() == '-') return std::nullopt;
    return value;
}

// Tamamı tek bir sonlu sayı olan metin.
std::optional<double> parseNumber(const std::string& s) {
    std::istringstream in(s);
    in.imbue(std::locale::classic());   // ondalık ayırıcı her zaman nokta
    double value = 0.0;
    if (s.empty() || !(in >> std::noskipws >> value) || in.peek() != EOF || !std::isfinite(value)) {
        return std::nullopt;
    }
    return value;
}

// "z=0.5"
std::optional<SliceRequest> parseSlice(const std::string& s) {
    if (s.size() < 3 || s[1] != '=') return std::nullopt;
    SliceRequest r;
    if (s[0] == 'x') r.axis = Axis::X;
    else if (s[0] == 'y') r.axis = Axis::Y;
    else if (s[0] == 'z') r.axis = Axis::Z;
    else return std::nullopt;
    const auto offset = parseNumber(s.substr(2));
    if (!offset) return std::nullopt;
    r.offset = *offset;
    return r;
}

// Solver'ın (cfd-simulation, Polygons.hpp) okuduğu biçim: satır başına "u v",
// konturlar arasında boş satır.
std::string outlineText(const std::vector<Outline>& outlines, const Options& opt) {
    std::ostringstream os;
    os.imbue(std::locale::classic());
    os << std::setprecision(17);
    os << "# meshcheck slice of " << std::filesystem::path(opt.inputPath).filename().string() << "\n";
    for (std::size_t k = 0; k < outlines.size(); ++k) {
        if (k > 0) os << "\n";
        for (const Point2& p : outlines[k]) {
            os << (p.u - opt.sliceOriginU) / opt.sliceUnit << " "
               << (p.v - opt.sliceOriginV) / opt.sliceUnit << "\n";
        }
    }
    return os.str();
}

} // namespace

std::string usage() {
    return "usage: meshcheck <file.stl|file.obj> [options]\n"
           "\n"
           "The format is chosen by the file extension (.stl or .obj, any letter case).\n"
           "\n"
           "options:\n"
           "  --json <file|->     also write the report as JSON; '-' writes JSON to stdout\n"
           "                      and suppresses the text report\n"
           "  --max-issues <N>    keep at most N located issues per issue type (default 100);\n"
           "                      totals are always reported as metrics\n"
           "  --slice <x|y|z>=<c> cut the mesh with the plane axis = c\n"
           "  --slice-out <file>  write the outlines of the cut (needed with --slice)\n"
           "  --slice-unit <h>    length that becomes 1 in the output (default 1)\n"
           "  --slice-origin <u,v> model point that becomes (0,0); u,v are x,y for a z cut,\n"
           "                      y,z for x and z,x for y (default 0,0)\n"
           "  -h, --help          show this help\n"
           "  --version           show the version\n"
           "\n"
           "exit codes:\n"
           "  0  no problems found\n"
           "  1  problems found (an analysis reported warnings or failed)\n"
           "  2  tool error (bad arguments, unreadable or malformed file, JSON not written)\n";
}

Result<Options> parseArgs(const std::vector<std::string>& args) {
    Options opt;
    bool haveInput = false;
    bool haveMaxIssues = false;
    bool onlyPositional = false;

    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];

        if (onlyPositional || a.empty() || a[0] != '-' || a == "-") {
            if (haveInput) return tl::unexpected(argError("unexpected extra argument '" + a + "'"));
            opt.inputPath = a;
            haveInput = true;
            continue;
        }
        if (a == "--") {
            onlyPositional = true;
            continue;
        }
        if (a == "-h" || a == "--help") {
            opt.help = true;
            continue;
        }
        if (a == "--version") {
            opt.version = true;
            continue;
        }

        // --name value  ya da  --name=value
        std::string name = a;
        std::optional<std::string> inlineValue;
        if (const auto eq = a.find('='); eq != std::string::npos && a.rfind("--", 0) == 0) {
            name = a.substr(0, eq);
            inlineValue = a.substr(eq + 1);
        }

        const bool sliceOption = name == "--slice" || name == "--slice-out" ||
                                 name == "--slice-unit" || name == "--slice-origin";
        if (name != "--json" && name != "--max-issues" && !sliceOption) {
            return tl::unexpected(argError("unknown option '" + a + "'"));
        }

        std::string value;
        if (inlineValue) {
            value = *inlineValue;
        } else {
            // Değer bir sonraki argüman; ama başka bir seçenek gibi görünüyorsa yutmayız.
            if (i + 1 >= args.size() || (args[i + 1].rfind("--", 0) == 0)) {
                return tl::unexpected(argError("option '" + name + "' needs a value"));
            }
            value = args[++i];
        }

        if (sliceOption) {
            const Error bad = argError("invalid value for " + name + ": '" + value + "'");
            if (name == "--slice") {
                if (opt.slice) return tl::unexpected(argError("option '--slice' given more than once"));
                opt.slice = parseSlice(value);
                if (!opt.slice) return tl::unexpected(bad);
            } else if (name == "--slice-out") {
                if (value.empty() || value == "-") return tl::unexpected(bad);
                opt.sliceOutPath = value;
            } else if (name == "--slice-unit") {
                const auto unit = parseNumber(value);
                if (!unit || *unit <= 0.0) return tl::unexpected(bad);
                opt.sliceUnit = *unit;
            } else {
                const auto comma = value.find(',');
                if (comma == std::string::npos) return tl::unexpected(bad);
                const auto u = parseNumber(value.substr(0, comma));
                const auto v = parseNumber(value.substr(comma + 1));
                if (!u || !v) return tl::unexpected(bad);
                opt.sliceOriginU = *u;
                opt.sliceOriginV = *v;
            }
        } else if (name == "--json") {
            if (opt.jsonPath) return tl::unexpected(argError("option '--json' given more than once"));
            if (value.empty()) return tl::unexpected(argError("option '--json' needs a non-empty value"));
            opt.jsonPath = value;
        } else {
            if (haveMaxIssues) {
                return tl::unexpected(argError("option '--max-issues' given more than once"));
            }
            auto n = parseCount(value);
            if (!n) {
                return tl::unexpected(
                    argError("--max-issues needs a non-negative integer, got '" + value + "'"));
            }
            opt.maxIssues = *n;
            haveMaxIssues = true;
        }
    }

    if (!opt.help && !opt.version && opt.slice.has_value() != opt.sliceOutPath.has_value()) {
        return tl::unexpected(argError("--slice and --slice-out must be given together"));
    }
    if (!opt.help && !opt.version && !haveInput) {
        return tl::unexpected(argError("no input file given"));
    }
    return opt;
}

int run(const std::vector<std::string>& args, std::ostream& out, std::ostream& err) {
    auto parsed = parseArgs(args);
    if (!parsed) {
        err << "error: " << parsed.error().message << "\n\n" << usage();
        return kExitToolError;
    }
    const Options& opt = *parsed;

    if (opt.help) {
        out << "meshcheck " << version() << " - mesh quality checker\n\n" << usage();
        return kExitOk;
    }
    if (opt.version) {
        out << "meshcheck " << version() << "\n";
        return kExitOk;
    }

    Timings timings;
    auto t0 = Clock::now();
    auto mesh = loadMesh(opt.inputPath);
    timings.loadMs = msSince(t0);
    if (!mesh) {
        err << "error: " << mesh.error().message << "\n";
        return kExitToolError;
    }

    t0 = Clock::now();
    auto topo = buildTopology(*mesh);
    timings.topologyMs = msSince(t0);
    if (!topo) {
        err << "error: " << topo.error().message << "\n";
        return kExitToolError;
    }

    // Tüm analizler aynı arayüzün (IAnalysis) arkasında: yenisi eklemek tek satır.
    ValidationOptions validationOptions;
    validationOptions.maxIssuesPerCode = opt.maxIssues;
    std::vector<std::unique_ptr<IAnalysis>> analyses;
    analyses.push_back(std::make_unique<StatisticsAnalysis>());
    analyses.push_back(std::make_unique<ValidationAnalysis>(validationOptions));

    Report report;
    report.generator = std::string("meshcheck ") + version();
    report.subject = opt.inputPath;
    report.unitNote = "unknown (source units not specified)";

    AnalysisContext ctx{*mesh, *topo};
    t0 = Clock::now();
    for (const auto& analysis : analyses) {
        auto result = analysis->run(ctx);
        if (!result) {
            err << "error: " << analysis->name() << ": " << result.error().message << "\n";
            return kExitToolError;
        }
        report.results.push_back(std::move(*result));
    }
    timings.analysesMs = msSince(t0);

    const bool jsonToStdout = opt.jsonPath && *opt.jsonPath == "-";
    if (!jsonToStdout) out << textReport(report, timings);

    if (opt.jsonPath) {
        if (jsonToStdout) {
            writeJson(out, report);
        } else {
            std::ofstream file(*opt.jsonPath, std::ios::binary | std::ios::trunc);
            if (!file) {
                err << "error: cannot open '" << *opt.jsonPath << "' for writing\n";
                return kExitToolError;
            }
            writeJson(file, report);
            file.flush();
            if (!file) {
                err << "error: failed to write '" << *opt.jsonPath << "'\n";
                return kExitToolError;
            }
        }
    }

    if (opt.slice) {
        const auto outlines = sliceMesh(*mesh, *topo, opt.slice->axis, opt.slice->offset);
        if (!outlines) {
            err << "error: " << outlines.error().message << "\n";
            return kExitToolError;
        }
        if (outlines->empty()) {
            err << "error: the slice plane does not cut the mesh\n";
            return kExitToolError;
        }
        std::ofstream file(*opt.sliceOutPath, std::ios::binary | std::ios::trunc);
        file << outlineText(*outlines, opt);
        file.flush();
        if (!file) {
            err << "error: failed to write '" << *opt.sliceOutPath << "'\n";
            return kExitToolError;
        }
        err << "slice: " << outlines->size() << " outline(s) written to " << *opt.sliceOutPath << "\n";
    }

    for (const auto& r : report.results) {
        if (r.status == AnalysisStatus::Warnings || r.status == AnalysisStatus::Failed) {
            return kExitProblemsFound;
        }
    }
    return kExitOk;
}

} // namespace meshkit::cli

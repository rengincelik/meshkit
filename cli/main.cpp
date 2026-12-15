#include <chrono>
#include <iomanip>
#include <iostream>

#include "meshkit/analysis/statistics.hpp"
#include "meshkit/io/stl_importer.hpp"
#include "meshkit/mesh/topology.hpp"
#include "meshkit/version.hpp"

namespace {

using Clock = std::chrono::steady_clock;

double msSince(Clock::time_point t0) {
    return std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
}

const char* severityName(meshkit::Severity s) {
    switch (s) {
        case meshkit::Severity::Info: return "info";
        case meshkit::Severity::Warning: return "warning";
        case meshkit::Severity::Error: return "error";
    }
    return "?";
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cout << "meshcheck " << meshkit::version() << "\nusage: meshcheck <file.stl>\n";
        return 1;
    }

    auto t0 = Clock::now();
    auto mesh = meshkit::loadStl(argv[1]);
    const double loadMs = msSince(t0);
    if (!mesh) {
        std::cerr << "error: " << mesh.error().message << "\n";
        return 2;
    }

    t0 = Clock::now();
    auto topo = meshkit::buildTopology(*mesh);
    const double topoMs = msSince(t0);
    if (!topo) {
        std::cerr << "error: " << topo.error().message << "\n";
        return 2;
    }

    t0 = Clock::now();
    meshkit::AnalysisContext ctx{*mesh, *topo};
    auto stats = meshkit::StatisticsAnalysis{}.run(ctx);
    const double statsMs = msSince(t0);
    if (!stats) {
        std::cerr << "error: " << stats.error().message << "\n";
        return 2;
    }

    std::cout << std::setprecision(12);
    std::cout << "file:   " << argv[1] << "\n"
              << "units:  unknown (source units not specified)\n\n"
              << "[" << stats->analysisName << "]\n";
    for (const auto& m : stats->metrics) {
        std::cout << "  " << m.name << " = " << m.value;
        if (!m.unit.empty() && m.unit != "count") std::cout << " " << m.unit;
        std::cout << "\n";
    }
    for (const auto& i : stats->issues) {
        std::cout << "  [" << severityName(i.severity) << "] " << i.code << ": " << i.message << "\n";
    }
    std::cout << "\ntiming: load " << loadMs << " ms, topology " << topoMs << " ms, statistics "
              << statsMs << " ms\n";
    return 0;
}

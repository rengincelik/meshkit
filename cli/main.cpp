#include <chrono>
#include <iomanip>
#include <iostream>
#include <memory>
#include <vector>

#include "meshkit/analysis/statistics.hpp"
#include "meshkit/analysis/validation.hpp"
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

const char* statusName(meshkit::AnalysisStatus s) {
    switch (s) {
        case meshkit::AnalysisStatus::NotRun: return "not run";
        case meshkit::AnalysisStatus::Passed: return "passed";
        case meshkit::AnalysisStatus::Warnings: return "warnings";
        case meshkit::AnalysisStatus::Failed: return "FAILED";
        case meshkit::AnalysisStatus::Cancelled: return "cancelled";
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

    // Tüm analizler aynı arayüzün (IAnalysis) arkasında: yenisi eklemek tek satır.
    std::vector<std::unique_ptr<meshkit::IAnalysis>> analyses;
    analyses.push_back(std::make_unique<meshkit::StatisticsAnalysis>());
    analyses.push_back(std::make_unique<meshkit::ValidationAnalysis>());

    std::cout << std::setprecision(12);
    std::cout << "file:   " << argv[1] << "\n"
              << "units:  unknown (source units not specified)\n";

    meshkit::AnalysisContext ctx{*mesh, *topo};
    double analysisMs = 0.0;
    for (const auto& analysis : analyses) {
        t0 = Clock::now();
        auto result = analysis->run(ctx);
        analysisMs += msSince(t0);
        if (!result) {
            std::cerr << "error: " << analysis->name() << ": " << result.error().message << "\n";
            return 2;
        }
        std::cout << "\n[" << result->analysisName << "] " << statusName(result->status) << "\n";
        for (const auto& m : result->metrics) {
            std::cout << "  " << m.name << " = " << m.value;
            if (!m.unit.empty() && m.unit != "count") std::cout << " " << m.unit;
            std::cout << "\n";
        }
        for (const auto& i : result->issues) {
            std::cout << "  [" << severityName(i.severity) << "] " << i.code << ": " << i.message << "\n";
        }
    }

    std::cout << "\ntiming: load " << loadMs << " ms, topology " << topoMs << " ms, analyses "
              << analysisMs << " ms\n";
    return 0;
}

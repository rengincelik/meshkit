#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace meshkit {

enum class Severity { Info, Warning, Error };

enum class AnalysisStatus { NotRun, Passed, Warnings, Failed, Cancelled };

struct IssueLocation {
    enum class Kind { None, Vertex, Edge, Face } kind = Kind::None;
    std::vector<std::uint32_t> indices;
};

struct Issue {
    std::string code;
    Severity severity = Severity::Info;
    std::string message;
    IssueLocation location;
};

struct Metric {
    std::string name;
    double value = 0.0;
    std::string unit;
};

struct AnalysisResult {
    std::string analysisName;
    AnalysisStatus status = AnalysisStatus::NotRun;
    std::vector<Issue> issues;
    std::vector<Metric> metrics;
    double elapsedSeconds = 0.0;
};

struct Report {
    int schemaVersion = 1;
    std::string generator;   // örn. "meshcheck 0.1.0"; boşsa JSON'a yazılmaz
    std::string subject;
    std::string unitNote;
    std::vector<AnalysisResult> results;
};

} // namespace meshkit

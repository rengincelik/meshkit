#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

#include "meshkit/cli/cli.hpp"
#include "meshkit/version.hpp"
#include "json_check.hpp"
#include "mesh_fixtures.hpp"

using namespace meshkit;
using namespace meshkit::cli;
using namespace meshkit::testing;
namespace fs = std::filesystem;

namespace {

std::string data(const std::string& name) { return std::string(MESHKIT_TEST_DATA_DIR) + "/" + name; }

struct RunResult {
    int code = -1;
    std::string out;
    std::string err;
};

RunResult runCli(const std::vector<std::string>& args) {
    std::ostringstream out, err;
    RunResult r;
    r.code = run(args, out, err);
    r.out = out.str();
    r.err = err.str();
    return r;
}

// Test bittiğinde silinen geçici dosya yolu.
class TempPath {
public:
    explicit TempPath(const std::string& name) {
        const auto* info = ::testing::UnitTest::GetInstance()->current_test_info();
        path_ = fs::temp_directory_path() /
                (std::string("meshkit_") + info->test_suite_name() + "_" + info->name() + "_" + name);
        std::error_code ec;
        fs::remove(path_, ec);
    }
    ~TempPath() {
        std::error_code ec;
        fs::remove(path_, ec);
    }
    std::string str() const { return path_.string(); }
    bool exists() const { return fs::exists(path_); }
    std::string read() const {
        std::ifstream f(path_, std::ios::binary);
        std::ostringstream ss;
        ss << f.rdbuf();
        return ss.str();
    }

private:
    fs::path path_;
};

void writeAsciiStl(const std::string& path, const std::vector<Tri>& tris) {
    std::ofstream o(path);
    o << std::setprecision(9) << "solid test\n";
    for (const Tri& t : tris) {
        o << "facet normal 0 0 0\nouter loop\n";
        for (const P& p : t) o << "vertex " << p[0] << " " << p[1] << " " << p[2] << "\n";
        o << "endloop\nendfacet\n";
    }
    o << "endsolid test\n";
}

const JsonValue* analysis(const JsonValue& doc, const std::string& name) {
    for (const auto& r : doc.get("results")->array)
        if (r.get("analysisName")->string == name) return &r;
    return nullptr;
}

double metric(const JsonValue& analysisJson, const std::string& name) {
    for (const auto& m : analysisJson.get("metrics")->array)
        if (m.get("name")->string == name) return m.get("value")->number;
    ADD_FAILURE() << "metric not found: " << name;
    return -1.0;
}

std::size_t countIssues(const JsonValue& analysisJson, const std::string& code) {
    std::size_t n = 0;
    for (const auto& i : analysisJson.get("issues")->array)
        if (i.get("code")->string == code) ++n;
    return n;
}

} // namespace

// --- parseArgs ---

TEST(CliParse, InputOnlyUsesDefaults) {
    auto o = parseArgs({"model.stl"});
    ASSERT_TRUE(o.has_value());
    EXPECT_EQ(o->inputPath, "model.stl");
    EXPECT_FALSE(o->jsonPath.has_value());
    EXPECT_EQ(o->maxIssues, 100u);
    EXPECT_FALSE(o->help);
    EXPECT_FALSE(o->version);
}

TEST(CliParse, AllOptionsInAnyOrder) {
    auto o = parseArgs({"--max-issues", "7", "m.stl", "--json", "out.json"});
    ASSERT_TRUE(o.has_value());
    EXPECT_EQ(o->inputPath, "m.stl");
    EXPECT_EQ(o->jsonPath, std::optional<std::string>("out.json"));
    EXPECT_EQ(o->maxIssues, 7u);
}

TEST(CliParse, EqualsFormIsAccepted) {
    auto o = parseArgs({"m.stl", "--json=out.json", "--max-issues=5"});
    ASSERT_TRUE(o.has_value());
    EXPECT_EQ(o->jsonPath, std::optional<std::string>("out.json"));
    EXPECT_EQ(o->maxIssues, 5u);
}

TEST(CliParse, DashMeansStdout) {
    for (const auto& args : {std::vector<std::string>{"m.stl", "--json", "-"},
                             std::vector<std::string>{"m.stl", "--json=-"}}) {
        auto o = parseArgs(args);
        ASSERT_TRUE(o.has_value());
        EXPECT_EQ(o->jsonPath, std::optional<std::string>("-"));
    }
}

TEST(CliParse, MaxIssuesZeroIsAllowed) {
    auto o = parseArgs({"m.stl", "--max-issues", "0"});
    ASSERT_TRUE(o.has_value());
    EXPECT_EQ(o->maxIssues, 0u);
}

TEST(CliParse, BadMaxIssuesValues) {
    for (const char* bad : {"abc", "-1", "+5", "", "1.5", "5x", " 5", "99999999999999999999999"}) {
        auto o = parseArgs({"m.stl", "--max-issues", bad});
        ASSERT_FALSE(o.has_value()) << "value: '" << bad << "'";
        EXPECT_EQ(o.error().code, ErrorCode::InvalidArgument);
    }
}

TEST(CliParse, MissingValues) {
    EXPECT_FALSE(parseArgs({"m.stl", "--json"}).has_value());
    EXPECT_FALSE(parseArgs({"m.stl", "--max-issues"}).has_value());
    // Değer olarak başka bir seçenek yutulmaz.
    auto o = parseArgs({"m.stl", "--json", "--max-issues", "5"});
    ASSERT_FALSE(o.has_value());
    EXPECT_NE(o.error().message.find("--json"), std::string::npos);
    EXPECT_FALSE(parseArgs({"m.stl", "--json="}).has_value());
}

TEST(CliParse, UnknownOptionsAndExtraArguments) {
    for (const auto& args : {std::vector<std::string>{"m.stl", "--bogus"},
                             std::vector<std::string>{"m.stl", "-x"},
                             std::vector<std::string>{"m.stl", "--json-file=a"},
                             std::vector<std::string>{"a.stl", "b.stl"}}) {
        auto o = parseArgs(args);
        ASSERT_FALSE(o.has_value());
        EXPECT_EQ(o.error().code, ErrorCode::InvalidArgument);
    }
}

TEST(CliParse, RepeatedOptionsAreErrors) {
    EXPECT_FALSE(parseArgs({"m.stl", "--json", "a", "--json", "b"}).has_value());
    EXPECT_FALSE(parseArgs({"m.stl", "--max-issues", "1", "--max-issues", "2"}).has_value());
}

TEST(CliParse, DoubleDashEndsOptions) {
    auto o = parseArgs({"--", "--weird-name.stl"});
    ASSERT_TRUE(o.has_value());
    EXPECT_EQ(o->inputPath, "--weird-name.stl");
}

TEST(CliParse, NoInputIsAnError) {
    auto o = parseArgs({});
    ASSERT_FALSE(o.has_value());
    EXPECT_EQ(o.error().code, ErrorCode::InvalidArgument);
    EXPECT_FALSE(parseArgs({"--json", "x.json"}).has_value());
}

TEST(CliParse, HelpAndVersionNeedNoInput) {
    auto h = parseArgs({"--help"});
    ASSERT_TRUE(h.has_value());
    EXPECT_TRUE(h->help);
    auto h2 = parseArgs({"-h"});
    ASSERT_TRUE(h2.has_value());
    EXPECT_TRUE(h2->help);
    auto v = parseArgs({"--version"});
    ASSERT_TRUE(v.has_value());
    EXPECT_TRUE(v->version);
}

// --- run: çıkış kodları ---

TEST(CliRun, CleanCubeExitsZero) {
    auto r = runCli({data("cube_binary.stl")});
    EXPECT_EQ(r.code, 0);
    EXPECT_NE(r.out.find("[statistics] passed"), std::string::npos) << r.out;
    EXPECT_NE(r.out.find("[validation] passed"), std::string::npos) << r.out;
    EXPECT_NE(r.out.find("timing:"), std::string::npos);
    EXPECT_TRUE(r.err.empty()) << r.err;
}

TEST(CliRun, MeshProblemsExitOne) {
    for (const char* file : {"open_cube.stl", "flipped_face.stl", "degenerate.stl", "non_manifold.stl"}) {
        auto r = runCli({data(file)});
        EXPECT_EQ(r.code, 1) << file << "\n" << r.out << r.err;
        EXPECT_TRUE(r.err.empty()) << file << ": " << r.err;
    }
}

TEST(CliRun, InfoOnlyFindingsDoNotFailTheRun) {
    // Köşeleri ayrık iki küp: "multiple_components" yalnızca Info, çıkış kodu 0 kalır.
    TempPath stl("two_cubes.stl");
    auto tris = cubeTris();
    for (const Tri& t : translatedTris(cubeTris(), 5.0, 0.0, 0.0)) tris.push_back(t);
    writeAsciiStl(stl.str(), tris);

    auto r = runCli({stl.str()});
    EXPECT_NE(r.out.find("multiple_components"), std::string::npos) << r.out;
    EXPECT_NE(r.out.find("[validation] passed"), std::string::npos) << r.out;
    EXPECT_EQ(r.code, 0);
}

TEST(CliRun, MissingFileExitsTwo) {
    auto r = runCli({data("does_not_exist.stl")});
    EXPECT_EQ(r.code, 2);
    EXPECT_EQ(r.err.rfind("error:", 0), 0u) << r.err;
    EXPECT_TRUE(r.out.empty()) << r.out;
}

TEST(CliRun, MalformedFileExitsTwo) {
    TempPath stl("broken.stl");
    {
        std::ofstream o(stl.str());
        o << "solid broken\nfacet normal 0 0 0\nouter loop\nvertex 0 0 0\nvertex 1 0 0\n";
    }
    auto r = runCli({stl.str()});
    EXPECT_EQ(r.code, 2);
    EXPECT_NE(r.err.find("error:"), std::string::npos) << r.err;
}

TEST(CliRun, NoArgumentsPrintsUsageAndExitsTwo) {
    auto r = runCli({});
    EXPECT_EQ(r.code, 2);
    EXPECT_NE(r.err.find("no input file"), std::string::npos) << r.err;
    EXPECT_NE(r.err.find("usage:"), std::string::npos) << r.err;
    EXPECT_TRUE(r.out.empty());
}

TEST(CliRun, BadOptionExitsTwoBeforeTouchingTheFile) {
    auto r = runCli({data("cube_binary.stl"), "--max-issues", "many"});
    EXPECT_EQ(r.code, 2);
    EXPECT_NE(r.err.find("--max-issues"), std::string::npos) << r.err;
    EXPECT_TRUE(r.out.empty()) << r.out;
}

TEST(CliRun, HelpAndVersionExitZero) {
    auto h = runCli({"--help"});
    EXPECT_EQ(h.code, 0);
    EXPECT_NE(h.out.find("usage: meshcheck"), std::string::npos);
    EXPECT_NE(h.out.find("--max-issues"), std::string::npos);
    EXPECT_NE(h.out.find("exit codes"), std::string::npos);
    EXPECT_TRUE(h.err.empty());

    auto v = runCli({"--version"});
    EXPECT_EQ(v.code, 0);
    EXPECT_EQ(v.out, std::string("meshcheck ") + version() + "\n");
}

// --- run: JSON ---

TEST(CliJson, StdoutIsPureJsonAndSuppressesText) {
    auto r = runCli({data("open_cube.stl"), "--json", "-"});
    EXPECT_EQ(r.code, 1);   // JSON istense de sorun çıkış kodunu değiştirir
    EXPECT_EQ(r.out.find("timing:"), std::string::npos);
    EXPECT_EQ(r.out.find("file:"), std::string::npos);

    auto doc = parseJson(r.out);
    ASSERT_TRUE(doc.has_value()) << r.out;
    EXPECT_EQ(doc->get("schemaVersion")->number, 1.0);
    EXPECT_EQ(doc->get("generator")->string, std::string("meshcheck ") + version());
    EXPECT_EQ(doc->get("subject")->string, data("open_cube.stl"));
    ASSERT_EQ(doc->get("results")->array.size(), 2u);
    EXPECT_EQ(analysis(*doc, "validation")->get("status")->string, "warnings");
    EXPECT_EQ(metric(*analysis(*doc, "validation"), "boundary_edge_count"), 4.0);
}

TEST(CliJson, FileGetsJsonAndTextStillPrints) {
    TempPath json("report.json");
    auto r = runCli({data("cube_ascii.stl"), "--json", json.str()});
    EXPECT_EQ(r.code, 0);
    EXPECT_NE(r.out.find("[validation] passed"), std::string::npos) << r.out;
    ASSERT_TRUE(json.exists());

    auto doc = parseJson(json.read());
    ASSERT_TRUE(doc.has_value()) << json.read();
    const JsonValue* stats = analysis(*doc, "statistics");
    ASSERT_NE(stats, nullptr);
    EXPECT_NEAR(metric(*stats, "surface_area"), 6.0, 1e-12);
    EXPECT_NEAR(metric(*stats, "signed_volume"), 1.0, 1e-12);
    EXPECT_EQ(analysis(*doc, "validation")->get("status")->string, "passed");
}

TEST(CliJson, FileIsOverwrittenNotAppended) {
    TempPath json("overwrite.json");
    {
        std::ofstream o(json.str());
        o << std::string(100000, 'x');
    }
    auto r = runCli({data("cube_ascii.stl"), "--json", json.str()});
    EXPECT_EQ(r.code, 0);
    EXPECT_TRUE(parseJson(json.read()).has_value());
}

TEST(CliJson, UnwritablePathExitsTwo) {
    const std::string bad = (fs::temp_directory_path() / "meshkit_no_such_dir" / "x" / "r.json").string();
    auto r = runCli({data("cube_ascii.stl"), "--json", bad});
    EXPECT_EQ(r.code, 2);
    EXPECT_NE(r.err.find("cannot open"), std::string::npos) << r.err;
}

TEST(CliJson, ToolErrorWritesNoJson) {
    TempPath json("never.json");
    auto r = runCli({data("does_not_exist.stl"), "--json", json.str()});
    EXPECT_EQ(r.code, 2);
    EXPECT_FALSE(json.exists());
}

TEST(CliJson, JsonAndTextReportTheSameNumbers) {
    auto json = runCli({data("open_cube.stl"), "--json", "-"});
    auto text = runCli({data("open_cube.stl")});
    auto doc = parseJson(json.out);
    ASSERT_TRUE(doc.has_value());
    // Text'te "boundary_edge_count = 4", JSON'da aynı değer.
    EXPECT_NE(text.out.find("boundary_edge_count = 4"), std::string::npos) << text.out;
    EXPECT_EQ(metric(*analysis(*doc, "validation"), "boundary_edge_count"), 4.0);
}

// --- run: --max-issues ---

TEST(CliMaxIssues, LimitsIssuesPerTypeButNotTotals) {
    auto r = runCli({data("open_cube.stl"), "--max-issues", "2", "--json", "-"});
    EXPECT_EQ(r.code, 1);
    auto doc = parseJson(r.out);
    ASSERT_TRUE(doc.has_value());
    const JsonValue& v = *analysis(*doc, "validation");
    EXPECT_EQ(countIssues(v, "boundary_edge"), 2u);
    EXPECT_EQ(countIssues(v, "issue_list_truncated"), 1u);
    EXPECT_EQ(metric(v, "boundary_edge_count"), 4.0);   // toplam kısılmaz
}

TEST(CliMaxIssues, ZeroKeepsOnlyTheTruncationNotice) {
    auto r = runCli({data("open_cube.stl"), "--max-issues=0", "--json", "-"});
    EXPECT_EQ(r.code, 1);   // sorun listesi boş olsa da mesh hâlâ sorunlu
    auto doc = parseJson(r.out);
    ASSERT_TRUE(doc.has_value());
    const JsonValue& v = *analysis(*doc, "validation");
    EXPECT_EQ(countIssues(v, "boundary_edge"), 0u);
    EXPECT_EQ(countIssues(v, "issue_list_truncated"), 1u);
    EXPECT_EQ(v.get("status")->string, "warnings");
    EXPECT_EQ(metric(v, "boundary_edge_count"), 4.0);
}

TEST(CliMaxIssues, DefaultKeepsEverythingForSmallMeshes) {
    auto r = runCli({data("open_cube.stl"), "--json", "-"});
    auto doc = parseJson(r.out);
    ASSERT_TRUE(doc.has_value());
    const JsonValue& v = *analysis(*doc, "validation");
    EXPECT_EQ(countIssues(v, "boundary_edge"), 4u);
    EXPECT_EQ(countIssues(v, "issue_list_truncated"), 0u);
}

// --- OBJ ---

TEST(CliObj, CleanObjCubeExitsZeroAndMatchesTheStlResult) {
    auto obj = runCli({data("cube_quads.obj"), "--json", "-"});
    auto stl = runCli({data("cube_binary.stl"), "--json", "-"});
    EXPECT_EQ(obj.code, 0) << obj.err;
    auto a = parseJson(obj.out);
    auto b = parseJson(stl.out);
    ASSERT_TRUE(a.has_value());
    ASSERT_TRUE(b.has_value());
    EXPECT_EQ(a->get("subject")->string, data("cube_quads.obj"));
    for (const char* name : {"surface_area", "signed_volume", "edge_count", "welded_vertex_count"}) {
        EXPECT_DOUBLE_EQ(metric(*analysis(*a, "statistics"), name), metric(*analysis(*b, "statistics"), name))
            << name;
    }
    // OBJ vertex'leri zaten paylaşımlı, STL'de 36 çorba vertex'i var.
    EXPECT_EQ(metric(*analysis(*a, "statistics"), "vertex_count"), 8.0);
    EXPECT_EQ(metric(*analysis(*b, "statistics"), "vertex_count"), 36.0);
}

TEST(CliObj, OpenObjCubeExitsOne) {
    auto r = runCli({data("open_cube.obj")});
    EXPECT_EQ(r.code, 1) << r.out << r.err;
    EXPECT_NE(r.out.find("boundary_edge_count = 4"), std::string::npos) << r.out;
}

TEST(CliObj, ExtensionIsCaseInsensitive) {
    TempPath obj("CUBE.OBJ");
    fs::copy_file(data("cube_quads.obj"), obj.str(), fs::copy_options::overwrite_existing);
    auto r = runCli({obj.str()});
    EXPECT_EQ(r.code, 0) << r.err;
}

TEST(CliObj, MalformedObjExitsTwoWithLineNumber) {
    TempPath obj("broken.obj");
    {
        std::ofstream o(obj.str());
        o << "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 7\n";
    }
    auto r = runCli({obj.str()});
    EXPECT_EQ(r.code, 2);
    EXPECT_NE(r.err.find("OBJ, line 4"), std::string::npos) << r.err;
}

TEST(CliObj, UnsupportedExtensionExitsTwoAndListsFormats) {
    auto r = runCli({"model.ply"});
    EXPECT_EQ(r.code, 2);
    EXPECT_NE(r.err.find(".stl"), std::string::npos) << r.err;
    EXPECT_NE(r.err.find(".obj"), std::string::npos) << r.err;
    EXPECT_TRUE(r.out.empty());
}

TEST(CliObj, HelpMentionsBothFormats) {
    auto r = runCli({"--help"});
    EXPECT_NE(r.out.find(".obj"), std::string::npos);
    EXPECT_NE(r.out.find(".stl"), std::string::npos);
}

TEST(CliSlice, WritesScaledOutline) {
    const auto path = std::filesystem::temp_directory_path() / "meshkit_slice_test.txt";
    const auto r = runCli({data("cube_binary.stl"), "--slice", "z=0.5", "--slice-out", path.string(),
                           "--slice-unit", "4", "--slice-origin", "-2,-1"});
    EXPECT_EQ(r.code, 0) << r.err;
    std::ifstream in(path);
    std::string header;
    std::getline(in, header);
    double u = 0, v = 0;
    int points = 0;
    while (in >> u >> v) {
        ++points;
        EXPECT_GE(u, 0.5);
        EXPECT_LE(u, 0.75);
        EXPECT_GE(v, 0.25);
        EXPECT_LE(v, 0.5);
    }
    EXPECT_GE(points, 4);
    std::filesystem::remove(path);
}

TEST(CliSlice, RejectsBadArguments) {
    const std::string cube = data("cube_binary.stl");
    EXPECT_EQ(runCli({cube, "--slice", "z=0.5"}).code, 2);
    EXPECT_EQ(runCli({cube, "--slice-out", "o.txt"}).code, 2);
    EXPECT_EQ(runCli({cube, "--slice", "w=1", "--slice-out", "o.txt"}).code, 2);
    EXPECT_EQ(runCli({cube, "--slice", "z=abc", "--slice-out", "o.txt"}).code, 2);
    EXPECT_EQ(runCli({cube, "--slice", "z=9", "--slice-out", "o.txt"}).code, 2);
}

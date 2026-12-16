#include <gtest/gtest.h>

#include <cmath>
#include <limits>
#include <sstream>
#include <string>

#include "meshkit/analysis/statistics.hpp"
#include "meshkit/analysis/validation.hpp"
#include "meshkit/report/json_writer.hpp"
#include "json_check.hpp"
#include "mesh_fixtures.hpp"

using namespace meshkit;
using namespace meshkit::testing;

namespace {

Report tinyReport() {
    Report rep;
    rep.generator = "unit-test 1.0";
    rep.subject = "a.stl";
    rep.unitNote = "model_units";

    AnalysisResult r;
    r.analysisName = "validation";
    r.status = AnalysisStatus::Warnings;
    r.elapsedSeconds = 0.5;
    r.metrics.push_back({"boundary_edge_count", 4.0, "count"});
    Issue i;
    i.code = "boundary_edge";
    i.severity = Severity::Warning;
    i.message = "edge 1-2";
    i.location.kind = IssueLocation::Kind::Edge;
    i.location.indices = {1, 2};
    r.issues.push_back(i);
    rep.results.push_back(r);
    return rep;
}

// Bir string'i tek başına yazdırıp JSON olarak geri okur (subject alanı üzerinden).
std::string roundTripString(const std::string& s) {
    Report rep;
    rep.subject = s;
    auto parsed = parseJson(toJson(rep, {false}));
    EXPECT_TRUE(parsed.has_value());
    if (!parsed) return "<parse error>";
    const JsonValue* v = parsed->get("subject");
    EXPECT_NE(v, nullptr);
    return v ? v->string : "<missing>";
}

} // namespace

TEST(JsonWriter, CompactGolden) {
    const std::string expected =
        R"({"schemaVersion":1,"generator":"unit-test 1.0","subject":"a.stl","unitNote":"model_units",)"
        R"("results":[{"analysisName":"validation","status":"warnings","elapsedSeconds":0.5,)"
        R"("metrics":[{"name":"boundary_edge_count","value":4,"unit":"count"}],)"
        R"("issues":[{"code":"boundary_edge","severity":"warning","message":"edge 1-2",)"
        R"("location":{"kind":"edge","indices":[1,2]}}]}]})";
    EXPECT_EQ(toJson(tinyReport(), {false}), expected);
}

TEST(JsonWriter, PrettyGolden) {
    Report rep;
    rep.subject = "x";
    rep.unitNote = "u";
    AnalysisResult r;
    r.analysisName = "a";
    r.status = AnalysisStatus::Passed;
    rep.results.push_back(r);

    const std::string expected =
        "{\n"
        "  \"schemaVersion\": 1,\n"
        "  \"subject\": \"x\",\n"
        "  \"unitNote\": \"u\",\n"
        "  \"results\": [\n"
        "    {\n"
        "      \"analysisName\": \"a\",\n"
        "      \"status\": \"passed\",\n"
        "      \"elapsedSeconds\": 0,\n"
        "      \"metrics\": [],\n"
        "      \"issues\": []\n"
        "    }\n"
        "  ]\n"
        "}\n";
    EXPECT_EQ(toJson(rep), expected);
}

TEST(JsonWriter, PrettyAndCompactAreTheSameDocument) {
    auto a = parseJson(toJson(tinyReport(), {true}));
    auto b = parseJson(toJson(tinyReport(), {false}));
    ASSERT_TRUE(a.has_value());
    ASSERT_TRUE(b.has_value());
    EXPECT_EQ(a->get("results")->array.size(), b->get("results")->array.size());
    EXPECT_EQ(toJson(tinyReport(), {true}).back(), '\n');
}

TEST(JsonWriter, GeneratorOmittedWhenEmpty) {
    Report rep;
    auto parsed = parseJson(toJson(rep));
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->get("generator"), nullptr);
    EXPECT_NE(parsed->get("schemaVersion"), nullptr);
}

TEST(JsonWriter, EmptyReportHasEmptyResultsArray) {
    Report rep;
    EXPECT_EQ(toJson(rep, {false}),
              R"({"schemaVersion":1,"subject":"","unitNote":"","results":[]})");
}

TEST(JsonWriter, EnumNames) {
    struct Case {
        AnalysisStatus status;
        const char* name;
    } statuses[] = {{AnalysisStatus::NotRun, "not_run"},   {AnalysisStatus::Passed, "passed"},
                    {AnalysisStatus::Warnings, "warnings"}, {AnalysisStatus::Failed, "failed"},
                    {AnalysisStatus::Cancelled, "cancelled"}};
    for (const auto& c : statuses) {
        Report rep;
        AnalysisResult r;
        r.status = c.status;
        rep.results.push_back(r);
        auto parsed = parseJson(toJson(rep));
        ASSERT_TRUE(parsed.has_value());
        EXPECT_EQ(parsed->get("results")->array[0].get("status")->string, c.name);
    }

    struct SevCase {
        Severity sev;
        const char* name;
    } sevs[] = {{Severity::Info, "info"}, {Severity::Warning, "warning"}, {Severity::Error, "error"}};
    for (const auto& c : sevs) {
        Report rep;
        AnalysisResult r;
        Issue i;
        i.severity = c.sev;
        r.issues.push_back(i);
        rep.results.push_back(r);
        auto parsed = parseJson(toJson(rep));
        ASSERT_TRUE(parsed.has_value());
        EXPECT_EQ(parsed->get("results")->array[0].get("issues")->array[0].get("severity")->string,
                  c.name);
    }

    struct KindCase {
        IssueLocation::Kind kind;
        const char* name;
    } kinds[] = {{IssueLocation::Kind::None, "none"},
                 {IssueLocation::Kind::Vertex, "vertex"},
                 {IssueLocation::Kind::Edge, "edge"},
                 {IssueLocation::Kind::Face, "face"}};
    for (const auto& c : kinds) {
        Report rep;
        AnalysisResult r;
        Issue i;
        i.location.kind = c.kind;
        r.issues.push_back(i);
        rep.results.push_back(r);
        auto parsed = parseJson(toJson(rep));
        ASSERT_TRUE(parsed.has_value());
        const JsonValue& loc =
            *parsed->get("results")->array[0].get("issues")->array[0].get("location");
        EXPECT_EQ(loc.get("kind")->string, c.name);
    }
}

TEST(JsonWriter, NumbersRoundTripExactly) {
    const double values[] = {0.0, -0.0, 1.0, -1.5, 0.1, 1.0 / 3.0, 59.21607123456789, 1e-300,
                             1.7976931348623157e308, 123456789.0, 1e21, 4.9406564584124654e-324};
    for (double v : values) {
        Report rep;
        AnalysisResult r;
        r.metrics.push_back({"m", v, ""});
        rep.results.push_back(r);
        auto parsed = parseJson(toJson(rep, {false}));
        ASSERT_TRUE(parsed.has_value()) << v;
        const double back = parsed->get("results")->array[0].get("metrics")->array[0].get("value")->number;
        EXPECT_EQ(back, v);
        EXPECT_EQ(std::signbit(back), std::signbit(v));
    }
}

TEST(JsonWriter, NonFiniteBecomesNull) {
    for (double v : {std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity(),
                     -std::numeric_limits<double>::infinity()}) {
        Report rep;
        AnalysisResult r;
        r.metrics.push_back({"m", v, ""});
        rep.results.push_back(r);
        const std::string json = toJson(rep, {false});
        auto parsed = parseJson(json);
        ASSERT_TRUE(parsed.has_value()) << json;
        EXPECT_TRUE(parsed->get("results")->array[0].get("metrics")->array[0].get("value")->isNull());
        EXPECT_EQ(json.find("nan"), std::string::npos);
        EXPECT_EQ(json.find("inf"), std::string::npos);
    }
}

TEST(JsonWriter, LargeIndicesAreExact) {
    Report rep;
    AnalysisResult r;
    Issue i;
    i.location.kind = IssueLocation::Kind::Face;
    i.location.indices = {4294967295u, 0u};
    r.issues.push_back(i);
    rep.results.push_back(r);
    const std::string json = toJson(rep, {false});
    EXPECT_NE(json.find("[4294967295,0]"), std::string::npos) << json;
}

TEST(JsonWriter, EscapesSpecialCharacters) {
    EXPECT_EQ(roundTripString("quote\" back\\ slash"), "quote\" back\\ slash");
    EXPECT_EQ(roundTripString("line1\nline2\ttab\rcr"), "line1\nline2\ttab\rcr");
    EXPECT_EQ(roundTripString(std::string("ctl\x01\x1f end")), std::string("ctl\x01\x1f end"));
    EXPECT_EQ(roundTripString(std::string("nul\0byte", 8)), std::string("nul\0byte", 8));

    Report rep;
    rep.subject = std::string("\x01\n\"\\", 4);
    EXPECT_EQ(toJson(rep, {false}),
              R"({"schemaVersion":1,"subject":"\u0001\n\"\\","unitNote":"","results":[]})");
}

TEST(JsonWriter, Utf8PassesThrough) {
    const std::string s = "d\xC3\xBC\xC5\x9F\xC3\xBCnce \xE2\x82\xAC \xF0\x9F\x98\x80";   // düşünce € 😀
    EXPECT_EQ(roundTripString(s), s);
    Report rep;
    rep.subject = s;
    EXPECT_NE(toJson(rep).find(s), std::string::npos);   // kaçışlanmadan yazılır
}

TEST(JsonWriter, InvalidUtf8BecomesReplacementCharacter) {
    const std::string kReplacement = "\xEF\xBF\xBD";   // U+FFFD
    // Windows'ta CP1254 argv'den gelebilecek tek baytlar.
    EXPECT_EQ(roundTripString("a\xFC" "b"), "a" + kReplacement + "b");
    EXPECT_EQ(roundTripString("\xFF"), kReplacement);
    // Kesik çok baytlı dizi.
    EXPECT_EQ(roundTripString("x\xE2\x82"), "x" + kReplacement + kReplacement);
    // Aşırı uzun kodlama (U+002F "/" için C0 AF) ve vekil (ED A0 80) geçersizdir.
    EXPECT_EQ(roundTripString("\xC0\xAF"), kReplacement + kReplacement);
    EXPECT_EQ(roundTripString("\xED\xA0\x80"), kReplacement + kReplacement + kReplacement);
    // 3 ve 4 baytlık aşırı uzun kodlamalar (E0 80 AF, F0 80 80 AF).
    EXPECT_EQ(roundTripString("\xE0\x80\xAF"), kReplacement + kReplacement + kReplacement);
    EXPECT_EQ(roundTripString("\xF0\x80\x80\xAF"),
              kReplacement + kReplacement + kReplacement + kReplacement);
    // U+10FFFF üstü.
    EXPECT_EQ(roundTripString("\xF4\x90\x80\x80"),
              kReplacement + kReplacement + kReplacement + kReplacement);
}

TEST(JsonWriter, CheckerRejectsBadJson) {
    // Doğrulayıcının kendisi de test edilir: yoksa "geçerli" demesi bir şey ifade etmez.
    for (const char* bad : {"", "{", "[1,]", "{\"a\":1,}", "{'a':1}", "[01]", "[1.]", "[.5]", "[NaN]",
                            "[Infinity]", "\"a\nb\"", "\"\\x\"", "[1] 2", "{\"a\" 1}", "[\"\\ud800\"]"}) {
        EXPECT_FALSE(parseJson(bad).has_value()) << bad;
    }
    for (const char* good : {"{}", "[]", "[1,2.5e-3,-0,true,false,null,\"\\u00e9\\ud83d\\ude00\"]",
                             " { \"a\" : [ ] } "}) {
        EXPECT_TRUE(parseJson(good).has_value()) << good;
    }
}

TEST(JsonWriter, RealCubeReportIsValidAndComplete) {
    auto mesh = soup(cubeTris());
    auto topo = buildTopology(mesh);
    ASSERT_TRUE(topo.has_value());
    AnalysisContext ctx{mesh, *topo};

    Report rep;
    rep.subject = "cube";
    auto stats = StatisticsAnalysis{}.run(ctx);
    auto valid = ValidationAnalysis{}.run(ctx);
    ASSERT_TRUE(stats.has_value());
    ASSERT_TRUE(valid.has_value());
    rep.results = {*stats, *valid};

    for (bool pretty : {true, false}) {
        auto parsed = parseJson(toJson(rep, {pretty}));
        ASSERT_TRUE(parsed.has_value());
        const auto& results = parsed->get("results")->array;
        ASSERT_EQ(results.size(), 2u);
        EXPECT_EQ(results[0].get("analysisName")->string, rep.results[0].analysisName);
        EXPECT_EQ(results[1].get("status")->string, "passed");

        // Her metric aynen geri okunabilmeli (hacim = 1, alan = 6).
        const auto& metrics = results[0].get("metrics")->array;
        ASSERT_EQ(metrics.size(), rep.results[0].metrics.size());
        for (std::size_t i = 0; i < metrics.size(); ++i) {
            EXPECT_EQ(metrics[i].get("name")->string, rep.results[0].metrics[i].name);
            EXPECT_EQ(metrics[i].get("value")->number, rep.results[0].metrics[i].value);
        }
    }
}

TEST(JsonWriter, WriteJsonMatchesToJson) {
    std::ostringstream os;
    writeJson(os, tinyReport(), {false});
    EXPECT_EQ(os.str(), toJson(tinyReport(), {false}));
}

#include <gtest/gtest.h>
#include "meshkit/report/result.hpp"
#include "meshkit/report/analysis_result.hpp"

using namespace meshkit;

static Result<int> parsePositive(int v) {
    if (v <= 0) return fail(ErrorCode::MalformedFile, "not positive");
    return v;
}

TEST(Result, CarriesValue) {
    auto r = parsePositive(5);
    ASSERT_TRUE(r.has_value());
    EXPECT_EQ(*r, 5);
}

TEST(Result, CarriesError) {
    auto r = parsePositive(-1);
    ASSERT_FALSE(r.has_value());
    EXPECT_EQ(r.error().code, ErrorCode::MalformedFile);
}

TEST(AnalysisResult, DefaultsAreNotRun) {
    AnalysisResult a;
    EXPECT_EQ(a.status, AnalysisStatus::NotRun);
    EXPECT_TRUE(a.issues.empty());
}

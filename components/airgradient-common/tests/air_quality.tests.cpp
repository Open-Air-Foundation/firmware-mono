#include "air_quality.h"
#include "measures_types.h"

#include <limits>

#include <catch2/catch_test_macros.hpp>

namespace {

void check_rgb(Rgb actual, Rgb expected) {
  CHECK(actual.r == expected.r);
  CHECK(actual.g == expected.g);
  CHECK(actual.b == expected.b);
}

} // namespace

TEST_CASE("Air quality: CO2 category boundaries", "[air_quality][co2]") {
  struct TestCase {
    int ppm;
    air_quality::Co2Category expected;
  };
  const TestCase cases[] = {
      {0, air_quality::Co2Category::Excellent},
      {400, air_quality::Co2Category::Excellent},
      {800, air_quality::Co2Category::Excellent},
      {801, air_quality::Co2Category::Acceptable},
      {1000, air_quality::Co2Category::Acceptable},
      {1001, air_quality::Co2Category::NotIdeal},
      {1500, air_quality::Co2Category::NotIdeal},
      {1501, air_quality::Co2Category::ToBeAvoided},
      {2000, air_quality::Co2Category::ToBeAvoided},
      {2001, air_quality::Co2Category::Unhealthy},
      {3000, air_quality::Co2Category::Unhealthy},
      {3001, air_quality::Co2Category::VeryUnhealthy},
      {10000, air_quality::Co2Category::VeryUnhealthy},
  };
  for (const auto &test : cases) {
    CAPTURE(test.ppm);
    CHECK(air_quality::co2_to_category(test.ppm) == test.expected);
  }
}

TEST_CASE("Air quality: invalid CO2 readings produce an invalid category and black",
          "[air_quality][co2]") {
  for (const int ppm : {std::numeric_limits<int>::min(), MeasuresInvalid::CO2,
                        MeasuresRange::MAX_VALID_CO2 + 1, std::numeric_limits<int>::max()}) {
    CAPTURE(ppm);
    const auto category = air_quality::co2_to_category(ppm);
    CHECK(category == air_quality::Co2Category::Invalid);
    check_rgb(air_quality::category_to_rgb(category), {0, 0, 0});
  }
}

TEST_CASE("Air quality: US AQI category colors preserve the Go palette", "[air_quality][color]") {
  struct TestCase {
    air_quality::UsAqiCategory category;
    Rgb expected;
  };
  const TestCase cases[] = {
      {air_quality::UsAqiCategory::Good, {0, 255, 0}},
      {air_quality::UsAqiCategory::Moderate, {255, 255, 0}},
      {air_quality::UsAqiCategory::UnhealthySensitive, {255, 128, 0}},
      {air_quality::UsAqiCategory::Unhealthy, {255, 0, 0}},
      {air_quality::UsAqiCategory::VeryUnhealthy, {128, 0, 128}},
      {air_quality::UsAqiCategory::Hazardous, {139, 69, 19}},
      {air_quality::UsAqiCategory::Invalid, {0, 0, 0}},
  };
  for (const auto &test : cases) {
    CAPTURE(static_cast<int>(test.category));
    check_rgb(air_quality::category_to_rgb(test.category), test.expected);
  }
}

TEST_CASE("Air quality: CO2 categories map to the agreed indicator colors",
          "[air_quality][co2][color]") {
  struct TestCase {
    air_quality::Co2Category category;
    Rgb expected;
  };
  const TestCase cases[] = {
      {air_quality::Co2Category::Excellent, {0, 255, 0}},
      {air_quality::Co2Category::Acceptable, {255, 255, 0}},
      {air_quality::Co2Category::NotIdeal, {255, 128, 0}},
      {air_quality::Co2Category::ToBeAvoided, {255, 0, 0}},
      {air_quality::Co2Category::Unhealthy, {128, 0, 128}},
      {air_quality::Co2Category::VeryUnhealthy, {139, 69, 19}},
      {air_quality::Co2Category::Invalid, {0, 0, 0}},
  };
  for (const auto &test : cases) {
    CAPTURE(static_cast<int>(test.category));
    check_rgb(air_quality::category_to_rgb(test.category), test.expected);
  }
}

TEST_CASE("Air quality: unknown categories map to black", "[air_quality][color]") {
  check_rgb(air_quality::category_to_rgb(static_cast<air_quality::UsAqiCategory>(255)), {0, 0, 0});
  check_rgb(air_quality::category_to_rgb(static_cast<air_quality::Co2Category>(255)), {0, 0, 0});
}

TEST_CASE("Air quality: GO IAQS PM2.5 sub-score", "[air_quality][goiaqs]") {
  struct TestCase {
    float ugm3;
    int expected;
  };
  const TestCase cases[] = {
      {0.0f, 10}, {5.0f, 9},  {10.0f, 8}, {10.4f, 8},  {10.5f, 7},  {11.0f, 7},
      {18.0f, 5}, {25.0f, 4}, {26.0f, 3}, {100.0f, 0}, {500.0f, 0},
  };
  for (const auto &test : cases) {
    CAPTURE(test.ugm3);
    CHECK(air_quality::pm25_to_goiaqs(test.ugm3) == test.expected);
  }
  CHECK(air_quality::pm25_to_goiaqs(-1.0f) == air_quality::INVALID_GOIAQS);
  CHECK(air_quality::pm25_to_goiaqs(std::numeric_limits<float>::quiet_NaN()) ==
        air_quality::INVALID_GOIAQS);
}

TEST_CASE("Air quality: GO IAQS CO2 sub-score", "[air_quality][goiaqs]") {
  struct TestCase {
    int ppm;
    int expected;
  };
  const TestCase cases[] = {
      {400, 10}, {450, 10}, {625, 9},  {800, 8},  {801, 7},
      {1400, 4}, {1401, 3}, {5000, 0}, {9000, 0},
  };
  for (const auto &test : cases) {
    CAPTURE(test.ppm);
    CHECK(air_quality::co2_to_goiaqs(test.ppm) == test.expected);
  }
  CHECK(air_quality::co2_to_goiaqs(-1) == air_quality::INVALID_GOIAQS);
  CHECK(air_quality::co2_to_goiaqs(20000) == air_quality::INVALID_GOIAQS);
}

TEST_CASE("Air quality: GO IAQS overall score", "[air_quality][goiaqs]") {
  constexpr int NONE = air_quality::INVALID_GOIAQS;
  struct TestCase {
    int subs[2];
    int expected;
  };
  const TestCase cases[] = {
      {{8, 7}, 7}, {{7, 8}, 7},    {{5, 5}, 4},    {{1, 1}, 0},          {{8, 8}, 8},
      {{0, 0}, 0}, {{NONE, 6}, 6}, {{6, NONE}, 6}, {{NONE, NONE}, NONE},
  };
  for (const auto &test : cases) {
    CAPTURE(test.subs[0], test.subs[1]);
    CHECK(air_quality::goiaqs_score(test.subs, 2) == test.expected);
  }
  const int one[] = {5};
  CHECK(air_quality::goiaqs_score(one, 1) == 5);
}

TEST_CASE("Air quality: GO IAQS categories and letters", "[air_quality][goiaqs]") {
  using air_quality::GoIaqsCategory;
  struct TestCase {
    int score;
    GoIaqsCategory category;
    char letter;
  };
  const TestCase cases[] = {
      {10, GoIaqsCategory::Good, 'A'},     {8, GoIaqsCategory::Good, 'A'},
      {7, GoIaqsCategory::Moderate, 'B'},  {4, GoIaqsCategory::Moderate, 'B'},
      {3, GoIaqsCategory::Unhealthy, 'Z'}, {0, GoIaqsCategory::Unhealthy, 'Z'},
      {-1, GoIaqsCategory::Invalid, '\0'}, {11, GoIaqsCategory::Invalid, '\0'},
  };
  for (const auto &test : cases) {
    CAPTURE(test.score);
    CHECK(air_quality::goiaqs_to_category(test.score) == test.category);
    CHECK(air_quality::goiaqs_letter(test.category) == test.letter);
  }
}

TEST_CASE("Air quality: GO IAQS category colors", "[air_quality][goiaqs][color]") {
  using air_quality::GoIaqsCategory;
  check_rgb(air_quality::category_to_rgb(GoIaqsCategory::Good), {100, 142, 255});
  check_rgb(air_quality::category_to_rgb(GoIaqsCategory::Moderate), {255, 128, 0});
  check_rgb(air_quality::category_to_rgb(GoIaqsCategory::Unhealthy), {255, 0, 0});
  check_rgb(air_quality::category_to_rgb(GoIaqsCategory::Invalid), {0, 0, 0});
}

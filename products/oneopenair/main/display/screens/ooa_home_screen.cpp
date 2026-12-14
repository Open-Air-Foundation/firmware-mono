/**
 * AirGradient OneOpenAir — Home screens
 *
 * AirGradient
 * https://airgradient.com
 *
 * CC BY-SA 4.0 Attribution-ShareAlike 4.0 International License
 */

#include "ooa_home_screen.h"

#include "air_quality.h"
#include "ooa_faces.h"
#include "ooa_screen_draw.h"
#include "ui/ooa_ui_model.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <variant>

namespace {

using namespace screen_draw;

constexpr int HOME_TOP = 15;        // first row below the rule under the view marks
constexpr int COLUMN_HEADER_H = 21; // Summary CO2 and PM2.5 header
constexpr int FIGURES_H = 64;       // Summary CO2 and PM2.5 columns
constexpr int STRIP_HEADER_H = 14;  // Summary reading strip header
constexpr int GLANCE_FOOT_Y = 99;   // top of the glance level band

const char *const UNIT_DEG_C = "\xc2\xb0"
                               "C";
const char *const UNIT_DEG_F = "\xc2\xb0"
                               "F";
const char *const UNIT_UGM3 = "\xc2\xb5g/m\xc2\xb3";

// The plot of a trend screen; an empty plot for other screens.
const Plot &plot_of(const DisplayValues &values) {
  static const Plot EMPTY_PLOT;
  const auto *trend = std::get_if<TrendData>(&values.data);
  return trend != nullptr ? trend->plot : EMPTY_PLOT;
}

// Copies text in capitals, truncated to size.
void to_upper(char *out, size_t size, const char *text) {
  size_t i = 0;
  for (; text[i] != '\0' && i + 1 < size; ++i) {
    const char c = text[i];
    out[i] = c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
  }
  out[i] = '\0';
}

// Category name of a GO IAQS score in capitals, for example "MODERATE".
void iaqs_category(char *out, size_t size, int score) {
  to_upper(out, size, ui_model::level_name(air_quality::goiaqs_to_category(score)));
}

char iaqs_letter(int score) {
  return air_quality::goiaqs_letter(air_quality::goiaqs_to_category(score));
}

const char *temperature_unit(bool fahrenheit) { return fahrenheit ? UNIT_DEG_F : UNIT_DEG_C; }

const char *pm25_unit(bool us_aqi) { return us_aqi ? "US AQI" : UNIT_UGM3; }

// PM2.5 as a whole number in µg/m³ or as its US AQI, or "-" when invalid.
void format_pm25(char *out, size_t size, const PMData &reading, bool us_aqi) {
  if (!reading.is_pm_25_valid()) {
    std::snprintf(out, size, "-");
    return;
  }
  if (us_aqi) {
    const int aqi = air_quality::pm25_to_us_aqi(reading.pm_25);
    if (aqi == air_quality::INVALID_AQI) {
      std::snprintf(out, size, "-");
    } else {
      std::snprintf(out, size, "%d", aqi);
    }
    return;
  }
  std::snprintf(out, size, "%ld", std::lround(reading.pm_25));
}

// Temperature with one decimal in the chosen unit, or "-" when invalid.
void format_temperature(char *out, size_t size, const TempHumData &reading, bool fahrenheit) {
  if (!reading.is_temp_valid()) {
    std::snprintf(out, size, "-");
    return;
  }
  float value = reading.temperature;
  if (fahrenheit) {
    value = value * 9.0f / 5.0f + 32.0f;
  }
  std::snprintf(out, size, "%.1f", static_cast<double>(value));
}

// Whole number, or "-" when the value is invalid.
void format_int(char *out, size_t size, bool valid, float value) {
  if (valid) {
    std::snprintf(out, size, "%d", static_cast<int>(std::lround(value)));
  } else {
    std::snprintf(out, size, "-");
  }
}

// One mark per Home view at the top centre: the current view a filled bar,
// the others outlined squares. A rule below spans the full width.
void view_marks(u8g2_t &r, const DisplayValues &values) {
  constexpr int SIZE = 8;
  constexpr int CURRENT_W = 2 * SIZE;
  constexpr int GAP = 4;
  constexpr int TOP = 2;
  const int count = values.marks.count;
  const int total_w = (count - 1) * (SIZE + GAP) + CURRENT_W;
  int x = (width(r) - total_w) / 2;
  for (int i = 0; i < count; ++i) {
    if (i == values.marks.current) {
      u8g2_DrawBox(&r, x, TOP, CURRENT_W, SIZE);
      x += CURRENT_W + GAP;
    } else {
      u8g2_DrawFrame(&r, x, TOP, SIZE, SIZE);
      x += SIZE + GAP;
    }
  }
  u8g2_DrawBox(&r, 0, HOME_TOP - 2, width(r), 2);
}

// Header behind a label. Light theme: a filled bar, and the caller draws its
// text in paper colour and sets the colour back to ink. Dark theme: a 1 px
// rule along the bottom only, so the inverted frame shows no white bar; the
// colour stays ink.
void header_bar(u8g2_t &r, int x, int y, int w, int h, bool dark) {
  if (dark) {
    u8g2_DrawBox(&r, x, y + h - 1, w, 1);
    return;
  }
  u8g2_DrawBox(&r, x, y, w, h);
  u8g2_SetDrawColor(&r, PAPER);
}

// CO2 or PM2.5 column: a header with the name and unit, the figure below.
void figure_column(u8g2_t &r, int x, int y, int w, const char *label, const char *unit,
                   const char *value, bool dark) {
  header_bar(r, x, y, w, COLUMN_HEADER_H, dark);
  u8g2_SetFont(&r, u8g2_font_logisoso16_tr);
  text(r, x + 6, y + 18, label);
  u8g2_SetFont(&r, u8g2_font_helvB08_tf);
  text_right(r, x + w - 6, y + 15, unit);
  u8g2_SetDrawColor(&r, INK);
  u8g2_SetFont(&r, u8g2_font_logisoso38_tn);
  text_centre(r, x + w / 2, y + FIGURES_H - 3, value);
}

// Band of a score on the Score scale: 0 Good (10-8), 1 Moderate (7-4),
// 2 Unhealthy (3-0).
int score_band(int score) {
  if (score >= 8) {
    return 0;
  }
  if (score >= 4) {
    return 1;
  }
  return 2;
}

// The pollutants with the lowest valid sub-score; -1 marks a missing one.
const char *dominant_names(int pm25, int co2) {
  if (pm25 < 0) {
    return "CO2";
  }
  if (co2 < 0 || pm25 < co2) {
    return "PM2.5";
  }
  if (co2 < pm25) {
    return "CO2";
  }
  return "PM2.5, CO2";
}

// GO IAQS score in 38 px followed by its letter in 24 px, "6(B)", centred on
// cx with the baseline at base.
void iaqs_figure(u8g2_t &r, int cx, int base, int score) {
  char value[8];
  std::snprintf(value, sizeof(value), "%d", score);
  char letter[8];
  std::snprintf(letter, sizeof(letter), "(%c)", iaqs_letter(score));
  u8g2_SetFont(&r, u8g2_font_logisoso24_tr);
  const int letter_w = text_width(r, letter);
  u8g2_SetFont(&r, u8g2_font_logisoso38_tn);
  const int value_w = text_width(r, value);
  const int x = cx - (value_w + 2 + letter_w) / 2;
  text(r, x, base, value);
  u8g2_SetFont(&r, u8g2_font_logisoso24_tr);
  text(r, x + value_w + 2, base, letter);
}

// GO IAQS column on Summary, laid out like figure_column: the category in
// place of the name in the header, the score and letter below.
void iaqs_column(u8g2_t &r, int x, int y, int w, int score, bool dark) {
  header_bar(r, x, y, w, COLUMN_HEADER_H, dark);
  char category[16];
  iaqs_category(category, sizeof(category), score);
  u8g2_SetFont(&r, u8g2_font_logisoso16_tr);
  text(r, x + 6, y + 18, category);
  u8g2_SetDrawColor(&r, INK);
  iaqs_figure(r, x + w / 2, y + FIGURES_H - 3, score);
}

// Five cells across the full width, split by 2 px gaps: a header with the
// name and unit, the value centred below. The dark theme adds a 2 px rule
// along the top of the strip in place of the header bars. With moved
// SLOT_CO2 or SLOT_PM25 that reading takes the place of VOC and NOx, in four
// cells.
void reading_strip(u8g2_t &r, int y, const DisplayValues &values, int moved) {
  const Measures &m = values.readings;
  const bool fahrenheit = values.style.fahrenheit;
  const bool dark = values.style.dark;
  char temp[16];
  format_temperature(temp, sizeof(temp), m.temp_hum_a, fahrenheit);
  char rh[16];
  char hpa[16];
  char voc[16];
  char nox[16];
  format_int(rh, sizeof(rh), m.temp_hum_a.is_hum_valid(), m.temp_hum_a.humidity);
  format_int(hpa, sizeof(hpa), m.pressure.is_pressure_valid(), m.pressure.pressure);
  format_int(voc, sizeof(voc), m.tvoc_nox.is_tvoc_index_valid(),
             static_cast<float>(m.tvoc_nox.tvoc_index));
  format_int(nox, sizeof(nox), m.tvoc_nox.is_nox_index_valid(),
             static_cast<float>(m.tvoc_nox.nox_index));
  char temp_label[16];
  std::snprintf(temp_label, sizeof(temp_label), "TEMP %s", temperature_unit(fahrenheit));
  const char *labels[] = {temp_label, "RH %", "hPa", "VOC", "NOx"};
  const char *texts[] = {temp, rh, hpa, voc, nox};
  const int cells = moved == ui_model::SLOT_NONE ? 5 : 4;
  constexpr int GAP = 2;
  const int w_all = width(r);
  const int h_all = height(r);
  const int cell_w = (w_all - (cells - 1) * GAP) / cells;
  char moved_label[24];
  char moved_value[16];
  if (moved == ui_model::SLOT_CO2) {
    std::snprintf(moved_label, sizeof(moved_label), "CO2 ppm");
    format_int(moved_value, sizeof(moved_value), m.co2.is_valid(), static_cast<float>(m.co2.co2));
  } else if (moved == ui_model::SLOT_PM25) {
    std::snprintf(moved_label, sizeof(moved_label), "PM2.5 %s", pm25_unit(values.style.us_aqi));
    u8g2_SetFont(&r, u8g2_font_helvB08_tf);
    if (text_width(r, moved_label) > w_all - 3 * (cell_w + GAP) - 4) {
      std::snprintf(moved_label, sizeof(moved_label), "PM2.5");
    }
    format_pm25(moved_value, sizeof(moved_value), m.pm_a, values.style.us_aqi);
  }
  if (moved != ui_model::SLOT_NONE) {
    labels[3] = moved_label;
    texts[3] = moved_value;
  }
  if (dark) {
    u8g2_DrawBox(&r, 0, y, w_all, 2);
  }
  for (int i = 0; i < cells; ++i) {
    const int x = i * (cell_w + GAP);
    const int w = i == cells - 1 ? w_all - x : cell_w;
    header_bar(r, x, y, w, STRIP_HEADER_H, dark);
    u8g2_SetFont(&r, u8g2_font_helvB08_tf);
    text_centre(r, x + w / 2, y + 11, labels[i]);
    u8g2_SetDrawColor(&r, INK);
    if (i > 0) {
      u8g2_DrawBox(&r, x - GAP, y + STRIP_HEADER_H, GAP, h_all - y - STRIP_HEADER_H);
    }
    u8g2_SetFont(&r, u8g2_font_logisoso16_tr);
    text_centre(r, x + w / 2, h_all - 5, texts[i]);
  }
}

// Name, short name and unit of a trend view.
struct TrendLabels {
  const char *name;
  const char *short_name;
  const char *unit;
};

TrendLabels trend_labels(Screen screen, bool fahrenheit, bool us_aqi) {
  switch (screen) {
  case Screen::Pm25Trend:
    return {"PM2.5", "PM2.5", pm25_unit(us_aqi)};
  case Screen::TempTrend:
    return {"Temperature", "Temp", temperature_unit(fahrenheit)};
  case Screen::RhTrend:
    return {"Humidity", "RH", "%"};
  default:
    break;
  }
  return {"CO2", "CO2", "ppm"};
}

// Current reading of a trend view, in the plot's decimals, or "-".
void trend_current(char *out, size_t size, const DisplayValues &values) {
  const Measures &m = values.readings;
  switch (values.screen) {
  case Screen::Pm25Trend:
    format_pm25(out, size, m.pm_a, values.style.us_aqi);
    return;
  case Screen::TempTrend:
    format_temperature(out, size, m.temp_hum_a, values.style.fahrenheit);
    return;
  case Screen::RhTrend:
    format_int(out, size, m.temp_hum_a.is_hum_valid(), m.temp_hum_a.humidity);
    return;
  default:
    break;
  }
  format_int(out, size, m.co2.is_valid(), static_cast<float>(m.co2.co2));
}

// A plot point in shown units.
float plot_value(const Plot &plot, int i) {
  return static_cast<float>(plot.points[i]) / std::pow(10.0f, plot.decimals);
}

// Lowest and highest points of a plot; false when every point is a gap.
bool plot_range(const Plot &plot, float &lo, float &hi) {
  bool any = false;
  for (int i = 0; i < plot.count; ++i) {
    if (plot.points[i] == Plot::GAP) {
      continue;
    }
    const float v = plot_value(plot, i);
    lo = any && lo < v ? lo : v;
    hi = any && hi > v ? hi : v;
    any = true;
  }
  return any;
}

void format_plot_value(char *out, size_t size, const Plot &plot, float value) {
  std::snprintf(out, size, "%.*f", plot.decimals, static_cast<double>(value));
}

// Name, "(min x max y)" and the current value with its unit. When the row
// is too wide the name falls back to its short form, then the brackets drop
// their words, then they are left out.
void trend_header(u8g2_t &r, int base, const DisplayValues &values, bool have_data, float lo,
                  float hi) {
  const TrendLabels labels =
      trend_labels(values.screen, values.style.fahrenheit, values.style.us_aqi);
  char current[16];
  trend_current(current, sizeof(current), values);
  const int w = width(r);
  u8g2_SetFont(&r, u8g2_font_helvB08_tf);
  const int unit_w = text_width(r, labels.unit);
  text_right(r, w - MARGIN, base, labels.unit);
  u8g2_SetFont(&r, u8g2_font_logisoso16_tr);
  const int current_w = text_width(r, current);
  text_right(r, w - MARGIN - unit_w - 3, base, current);
  const int room = w - 2 * MARGIN - unit_w - 3 - current_w - 10;

  char stats[2][40] = {"", ""};
  if (have_data) {
    char a[12];
    char b[12];
    format_plot_value(a, sizeof(a), plot_of(values), lo);
    format_plot_value(b, sizeof(b), plot_of(values), hi);
    std::snprintf(stats[0], sizeof(stats[0]), "(min %s max %s)", a, b);
    std::snprintf(stats[1], sizeof(stats[1]), "(%s-%s)", a, b);
  }
  const int name_w = text_width(r, labels.name);
  const int short_w = text_width(r, labels.short_name);
  u8g2_SetFont(&r, u8g2_font_helvR08_tr);
  const int stats_w[2] = {text_width(r, stats[0]), text_width(r, stats[1])};
  const char *name = labels.short_name;
  int shown_name_w = short_w;
  const char *shown = nullptr;
  if (name_w + stats_w[0] <= room) {
    name = labels.name;
    shown_name_w = name_w;
    shown = stats[0];
  } else if (short_w + stats_w[0] <= room) {
    shown = stats[0];
  } else if (short_w + stats_w[1] <= room) {
    shown = stats[1];
  }
  u8g2_SetFont(&r, u8g2_font_logisoso16_tr);
  text(r, MARGIN, base, name);
  if (shown != nullptr) {
    u8g2_SetFont(&r, u8g2_font_helvR08_tr);
    text(r, MARGIN + shown_name_w + 4, base, shown);
  }
}

// Draws the plot points as a 2 px line, the newest at x1 and the others
// x_step apart to its left. A point after a gap starts with a square.
void plot_line(u8g2_t &r, const Plot &plot, int x1, float x_step, int bottom, float axis_lo,
               float y_scale) {
  bool have_prev = false;
  int px = 0;
  int py = 0;
  for (int i = 0; i < plot.count; ++i) {
    if (plot.points[i] == Plot::GAP) {
      have_prev = false;
      continue;
    }
    const int x = x1 - static_cast<int>((plot.count - 1 - i) * x_step + 0.5f);
    const int y = bottom - static_cast<int>((plot_value(plot, i) - axis_lo) * y_scale + 0.5f);
    if (have_prev) {
      u8g2_DrawLine(&r, px, py - 1, x, y - 1);
      u8g2_DrawLine(&r, px, py, x, y);
    } else {
      u8g2_DrawBox(&r, x, y - 1, 2, 2);
    }
    have_prev = true;
    px = x;
    py = y;
  }
}

// Writes a time before now as "-N h" for whole hours, otherwise "-N min".
void format_time_ago(char *out, size_t size, unsigned minutes) {
  if (minutes >= 60 && minutes % 60 == 0) {
    std::snprintf(out, size, "-%u h", minutes / 60);
  } else {
    std::snprintf(out, size, "-%u min", minutes);
  }
}

// Writes the uptime as days and hours, hours and minutes, or minutes.
void format_uptime(char *out, size_t size, uint32_t minutes) {
  const unsigned long days = minutes / (24 * 60);
  const unsigned long hours = (minutes / 60) % 24;
  const unsigned long mins = minutes % 60;
  if (days > 0) {
    std::snprintf(out, size, "%lu d %lu h", days, hours);
  } else if (hours > 0) {
    std::snprintf(out, size, "%lu h %02lu min", hours, mins);
  } else {
    std::snprintf(out, size, "%lu min", mins);
  }
}

// Simple layout: fewer labels and larger figures.

// Simple Summary: the name line, the figure baseline and the rule under them.
constexpr int SIMPLE_NAME_BASE = HOME_TOP + 13;
constexpr int SIMPLE_FIGURE_BASE = SIMPLE_NAME_BASE + 42;
constexpr int SIMPLE_RULE_Y = SIMPLE_FIGURE_BASE + 8;

// A water drop 7 px wide standing on base, centred on cx.
void drop_icon(u8g2_t &r, int cx, int base) {
  u8g2_DrawTriangle(&r, cx, base - 9, cx - 3, base - 4, cx + 4, base - 4);
  u8g2_DrawDisc(&r, cx, base - 3, 3, U8G2_DRAW_ALL);
}

// CO2 and PM2.5 as large figures under a small name and unit, a thin rule,
// then temperature, humidity and pressure with their units and VOC over NOx
// in small type, spread across one row. A GO IAQS score takes the half of
// the better reading, which moves to the row in place of VOC and NOx.
void draw_summary_simple(u8g2_t &r, const DisplayValues &values) {
  constexpr int NAME_BASE = SIMPLE_NAME_BASE;
  constexpr int FIGURE_BASE = SIMPLE_FIGURE_BASE;
  constexpr int RULE_Y = SIMPLE_RULE_Y;
  constexpr int DROP_W = 9;
  constexpr int GAS_LINE_H = 10;
  const Measures &m = values.readings;
  const int w = width(r);
  const int row_base = height(r) - 9;
  const int half = w / 2;
  const auto *summary = std::get_if<SummaryData>(&values.data);
  int slot = ui_model::SLOT_NONE;
  int score = -1;
  if (summary != nullptr && summary->iaqs_score >= 0) {
    slot = summary->iaqs_slot;
    score = summary->iaqs_score;
  }

  char co2[16];
  char pm25[16];
  format_int(co2, sizeof(co2), m.co2.is_valid(), static_cast<float>(m.co2.co2));
  format_pm25(pm25, sizeof(pm25), m.pm_a, values.style.us_aqi);
  const struct {
    const char *name;
    const char *unit;
    const char *value;
  } figures[2] = {{"CO2", "ppm", co2}, {"PM2.5", pm25_unit(values.style.us_aqi), pm25}};
  for (int i = 0; i < 2; ++i) {
    const int x = i == 0 ? 0 : half;
    const int cx = i == 0 ? half / 2 : half + (w - half) / 2;
    if (i == slot) {
      char category[16];
      iaqs_category(category, sizeof(category), score);
      u8g2_SetFont(&r, u8g2_font_helvB10_tr);
      text(r, x + MARGIN, NAME_BASE, category);
      iaqs_figure(r, cx, FIGURE_BASE, score);
      continue;
    }
    u8g2_SetFont(&r, u8g2_font_helvB10_tr);
    text(r, x + MARGIN, NAME_BASE, figures[i].name);
    const int name_w = text_width(r, figures[i].name);
    u8g2_SetFont(&r, u8g2_font_helvB08_tf);
    text(r, x + MARGIN + name_w + 4, NAME_BASE, figures[i].unit);
    u8g2_SetFont(&r, u8g2_font_logisoso38_tn);
    text_centre(r, cx, FIGURE_BASE, figures[i].value);
  }
  u8g2_DrawHLine(&r, MARGIN, RULE_Y, w - 2 * MARGIN);

  char temp[16];
  char rh[16];
  char hpa[16];
  format_temperature(temp, sizeof(temp), m.temp_hum_a, values.style.fahrenheit);
  format_int(rh, sizeof(rh), m.temp_hum_a.is_hum_valid(), m.temp_hum_a.humidity);
  format_int(hpa, sizeof(hpa), m.pressure.is_pressure_valid(), m.pressure.pressure);
  const char *moved = co2;
  const char *moved_unit = "ppm";
  if (slot == ui_model::SLOT_PM25) {
    moved = pm25;
    moved_unit = pm25_unit(values.style.us_aqi);
  }
  const struct {
    const char *value;
    const char *unit;
    bool drop;
  } items[4] = {
      {temp, temperature_unit(values.style.fahrenheit), false},
      {rh, "%", true},
      {hpa, "hPa", false},
      {moved, moved_unit, false},
  };
  int item_count = 3;
  if (slot != ui_model::SLOT_NONE) {
    item_count = 4;
  }
  int widths[4] = {};
  int total = 0;
  for (int i = 0; i < item_count; ++i) {
    u8g2_SetFont(&r, u8g2_font_helvB08_tf);
    widths[i] = text_width(r, items[i].unit) + 1;
    u8g2_SetFont(&r, u8g2_font_logisoso16_tr);
    widths[i] += text_width(r, items[i].value);
    if (items[i].drop) {
      widths[i] += DROP_W;
    }
    total += widths[i];
  }

  // VOC over NOx: names left, values right-aligned so the digits line up.
  char voc[16];
  char nox[16];
  format_int(voc, sizeof(voc), m.tvoc_nox.is_tvoc_index_valid(),
             static_cast<float>(m.tvoc_nox.tvoc_index));
  format_int(nox, sizeof(nox), m.tvoc_nox.is_nox_index_valid(),
             static_cast<float>(m.tvoc_nox.nox_index));
  int gas_w = 0;
  if (slot == ui_model::SLOT_NONE) {
    u8g2_SetFont(&r, u8g2_font_helvR08_tr);
    const int name_w = std::max(text_width(r, "VOC"), text_width(r, "NOx"));
    u8g2_SetFont(&r, u8g2_font_helvB08_tf);
    gas_w = name_w + 4 + std::max(text_width(r, voc), text_width(r, nox));
    total += gas_w;
  }

  // Four groups either way: three gaps.
  const int gap = (w - 2 * MARGIN - total) / 3;
  int x = MARGIN;
  for (int i = 0; i < item_count; ++i) {
    int item_x = x;
    if (items[i].drop) {
      drop_icon(r, item_x + 3, row_base);
      item_x += DROP_W;
    }
    u8g2_SetFont(&r, u8g2_font_logisoso16_tr);
    text(r, item_x, row_base, items[i].value);
    item_x += text_width(r, items[i].value) + 1;
    u8g2_SetFont(&r, u8g2_font_helvB08_tf);
    text(r, item_x, row_base, items[i].unit);
    x += widths[i] + gap;
  }
  if (slot != ui_model::SLOT_NONE) {
    return;
  }
  const int gas_x = w - MARGIN - gas_w;
  u8g2_SetFont(&r, u8g2_font_helvR08_tr);
  text(r, gas_x, row_base - GAS_LINE_H, "VOC");
  text(r, gas_x, row_base, "NOx");
  u8g2_SetFont(&r, u8g2_font_helvB08_tf);
  text_right(r, w - MARGIN, row_base - GAS_LINE_H, voc);
  text_right(r, w - MARGIN, row_base, nox);
}

// The score in 58 px with "/10", its category and letter, the three bands
// as a bar with a marker over the score, and the pollutants behind it.
void draw_score_simple(u8g2_t &r, const DisplayValues &values) {
  constexpr int NUM_BASE = 76;
  constexpr int RIGHT_X = 100;
  constexpr int BAR_Y = 86;
  constexpr int BAR_H = 8;
  constexpr int BAND_GAP = 4;
  constexpr int BAND_UNITS[3] = {3, 4, 4};
  constexpr const char *BAND_NAMES[3] = {"Good", "Moderate", "Unhealthy"};
  const auto *data = std::get_if<ScoreData>(&values.data);
  const ScoreData empty;
  const ScoreData &score_data = data != nullptr ? *data : empty;
  const int score = score_data.score;
  const int w = width(r);

  char value[12] = "-";
  if (score >= 0) {
    std::snprintf(value, sizeof(value), "%d", score);
  }
  u8g2_SetFont(&r, u8g2_font_logisoso58_tn);
  text(r, MARGIN, NUM_BASE, value);
  const int value_w = text_width(r, value);
  u8g2_SetFont(&r, u8g2_font_helvB10_tr);
  text(r, MARGIN + value_w + 4, NUM_BASE, "/10");

  u8g2_SetFont(&r, u8g2_font_helvB08_tf);
  text(r, RIGHT_X, 30, "GO IAQS SCORE");
  if (score >= 0) {
    char category[16];
    iaqs_category(category, sizeof(category), score);
    char line[24];
    std::snprintf(line, sizeof(line), "%s (%c)", category, iaqs_letter(score));
    u8g2_SetFont(&r, u8g2_font_helvB14_tf);
    text(r, RIGHT_X, 56, line);
  } else {
    u8g2_SetFont(&r, u8g2_font_helvB10_tr);
    text(r, RIGHT_X, 52, "Waiting for data");
  }

  // One unit per score value, 10 at the left: Good outlined, Moderate
  // filled, Unhealthy hatched.
  const int unit = (w - 2 * MARGIN - 2 * BAND_GAP) / 11;
  int x = MARGIN;
  u8g2_SetFont(&r, u8g2_font_helvR08_tr);
  for (int b = 0; b < 3; ++b) {
    const int band_w = BAND_UNITS[b] * unit;
    if (b == 1) {
      u8g2_DrawBox(&r, x, BAR_Y, band_w, BAR_H);
    } else {
      u8g2_DrawFrame(&r, x, BAR_Y, band_w, BAR_H);
    }
    if (b == 2) {
      for (int yy = BAR_Y + 1; yy < BAR_Y + BAR_H - 1; ++yy) {
        for (int xx = x + 1; xx < x + band_w - 1; ++xx) {
          if ((xx + yy) % 4 == 0) {
            u8g2_DrawPixel(&r, xx, yy);
          }
        }
      }
    }
    text_centre(r, x + band_w / 2, BAR_Y + BAR_H + 10, BAND_NAMES[b]);
    x += band_w + BAND_GAP;
  }
  if (score >= 0) {
    const int marker_x = MARGIN + (10 - score) * unit + score_band(score) * BAND_GAP + unit / 2;
    u8g2_DrawTriangle(&r, marker_x - 5, BAR_Y - 7, marker_x + 6, BAR_Y - 7, marker_x, BAR_Y - 1);
  }

  char cause[40] = "Main cause: -";
  if (score >= 0) {
    std::snprintf(cause, sizeof(cause), "Main cause: %s",
                  dominant_names(score_data.pm25, score_data.co2));
  }
  u8g2_SetFont(&r, u8g2_font_helvB08_tf);
  text(r, MARGIN, height(r) - 4, cause);
}

// The face of the level at the left, the name and unit above the figure in
// 50 px (38 px when it does not fit) on the right.
void draw_glance_simple(u8g2_t &r, const DisplayValues &values) {
  constexpr int FIT_MARGIN = 6; // Logisoso glyphs reach past their advance width
  const int w = width(r);
  const int face_cy = HOME_TOP + (height(r) - HOME_TOP) / 2;
  const int area_x = MARGIN + faces::FACE_SIZE + 6;
  const int area_w = w - MARGIN - area_x;
  const int area_cx = area_x + area_w / 2;
  const int name_base = HOME_TOP + 22;
  const int value_base = face_cy + 34;
  const Measures &m = values.readings;
  const bool co2 = values.screen == Screen::Co2Glance;
  const char *label = co2 ? "CO2" : "PM2.5";
  const char *unit = co2 ? "ppm" : pm25_unit(values.style.us_aqi);
  char value[16];
  if (co2) {
    format_int(value, sizeof(value), m.co2.is_valid(), static_cast<float>(m.co2.co2));
  } else {
    format_pm25(value, sizeof(value), m.pm_a, values.style.us_aqi);
  }

  u8g2_SetFont(&r, u8g2_font_logisoso16_tr);
  const int label_w = text_width(r, label);
  u8g2_SetFont(&r, u8g2_font_helvB08_tf);
  const int label_x = area_cx - (label_w + 4 + text_width(r, unit)) / 2;
  text(r, label_x + label_w + 4, name_base, unit);
  u8g2_SetFont(&r, u8g2_font_logisoso16_tr);
  text(r, label_x, name_base, label);

  const auto *glance = std::get_if<GlanceData>(&values.data);
  if (glance != nullptr) {
    faces::draw_face(r, MARGIN + faces::FACE_SIZE / 2, face_cy, glance->face);
  }
  u8g2_SetFont(&r, u8g2_font_logisoso50_tn);
  if (text_width(r, value) + FIT_MARGIN > area_w) {
    u8g2_SetFont(&r, u8g2_font_logisoso38_tn);
  }
  text_centre(r, area_cx, value_base, value);
}

// Full Summary: CO2 and PM2.5 columns, or the GO IAQS score in one, over the
// reading strip.
void draw_summary_full(u8g2_t &renderer, const DisplayValues &values) {
  const Measures &m = values.readings;
  char co2[16];
  char pm25[16];
  format_int(co2, sizeof(co2), m.co2.is_valid(), static_cast<float>(m.co2.co2));
  format_pm25(pm25, sizeof(pm25), m.pm_a, values.style.us_aqi);
  const auto *summary = std::get_if<SummaryData>(&values.data);
  int slot = ui_model::SLOT_NONE;
  if (summary != nullptr && summary->iaqs_score >= 0) {
    slot = summary->iaqs_slot;
  }
  const int w = width(renderer);
  const int half = (w - 2) / 2;
  if (slot == ui_model::SLOT_CO2) {
    iaqs_column(renderer, 0, HOME_TOP, half, summary->iaqs_score, values.style.dark);
  } else {
    figure_column(renderer, 0, HOME_TOP, half, "CO2", "ppm", co2, values.style.dark);
  }
  if (slot == ui_model::SLOT_PM25) {
    iaqs_column(renderer, half + 2, HOME_TOP, w - half - 2, summary->iaqs_score, values.style.dark);
  } else {
    figure_column(renderer, half + 2, HOME_TOP, w - half - 2, "PM2.5",
                  pm25_unit(values.style.us_aqi), pm25, values.style.dark);
  }
  u8g2_DrawBox(&renderer, half, HOME_TOP + COLUMN_HEADER_H, 2, FIGURES_H - COLUMN_HEADER_H);
  reading_strip(renderer, HOME_TOP + FIGURES_H + 1, values, slot);
}

// Inverts, with XOR, the figure column of each metric in the alert; the whole
// area under the marks when no column shows one of them.
void invert_alert(u8g2_t &r, const DisplayValues &values) {
  const auto *summary = std::get_if<SummaryData>(&values.data);
  if (summary == nullptr || summary->alert_inverted == 0) {
    return;
  }
  const int w = width(r);
  int half = (w - 2) / 2;
  int gap = 2;
  int bottom = HOME_TOP + FIGURES_H;
  if (values.style.simple) {
    half = w / 2;
    gap = 0;
    bottom = SIMPLE_RULE_Y;
  }
  int slot = ui_model::SLOT_NONE;
  if (summary->iaqs_score >= 0) {
    slot = summary->iaqs_slot;
  }
  const struct {
    uint8_t bit;
    int x;
    int width;
  } columns[2] = {{ui_model::ALERT_CO2, 0, half},
                  {ui_model::ALERT_PM25, half + gap, w - half - gap}};
  u8g2_SetDrawColor(&r, 2); // XOR
  bool any = false;
  for (int i = 0; i < 2; ++i) {
    if ((summary->alert_inverted & columns[i].bit) != 0 && i != slot) {
      u8g2_DrawBox(&r, columns[i].x, HOME_TOP, columns[i].width, bottom - HOME_TOP);
      any = true;
    }
  }
  if (!any) {
    u8g2_DrawBox(&r, 0, HOME_TOP, w, height(r) - HOME_TOP);
  }
  u8g2_SetDrawColor(&r, screen_draw::INK);
}

} // namespace

void draw_summary_screen(u8g2_t &renderer, const DisplayValues &values) {
  begin(renderer);
  view_marks(renderer, values);
  if (values.style.simple) {
    draw_summary_simple(renderer, values);
  } else {
    draw_summary_full(renderer, values);
  }
  invert_alert(renderer, values);
}

void draw_score_screen(u8g2_t &renderer, const DisplayValues &values) {
  constexpr int NUM_BASE = 58;
  constexpr int RIGHT_X = 104;
  constexpr int LETTER_BOX = 22;
  constexpr int CELL_Y = 66;
  constexpr int CELL_H = 15;
  constexpr int CELL_GAP = 2;
  constexpr int BAND_GAP = 6;
  constexpr int SCALE_CELLS = 11;
  constexpr int RULE_Y = 101;
  constexpr int FOOT_BASE = 116;
  begin(renderer);
  view_marks(renderer, values);
  if (values.style.simple) {
    draw_score_simple(renderer, values);
    return;
  }
  const auto *data = std::get_if<ScoreData>(&values.data);
  const ScoreData empty;
  const ScoreData &score_data = data != nullptr ? *data : empty;
  const int score = score_data.score;
  const int w = width(renderer);

  char value[12] = "-";
  if (score >= 0) {
    std::snprintf(value, sizeof(value), "%d", score);
  }
  u8g2_SetFont(&renderer, u8g2_font_logisoso38_tn);
  text(renderer, MARGIN, NUM_BASE, value);
  const int value_w = text_width(renderer, value);
  u8g2_SetFont(&renderer, u8g2_font_helvB10_tr);
  text(renderer, MARGIN + value_w + 4, NUM_BASE, "/10");

  u8g2_SetFont(&renderer, u8g2_font_helvB08_tf);
  text(renderer, RIGHT_X, 28, "GO IAQS SCORE");
  if (score >= 0) {
    u8g2_DrawBox(&renderer, RIGHT_X, 34, LETTER_BOX, LETTER_BOX);
    u8g2_SetDrawColor(&renderer, PAPER);
    u8g2_SetFont(&renderer, u8g2_font_helvB14_tf);
    const char letter[2] = {iaqs_letter(score), '\0'};
    text_centre(renderer, RIGHT_X + LETTER_BOX / 2, 34 + 18, letter);
    u8g2_SetDrawColor(&renderer, INK);
    char category[16];
    iaqs_category(category, sizeof(category), score);
    u8g2_SetFont(&renderer, u8g2_font_helvB08_tf);
    text(renderer, RIGHT_X + LETTER_BOX + 6, 52, category);
  } else {
    u8g2_SetFont(&renderer, u8g2_font_helvB10_tr);
    text(renderer, RIGHT_X, 52, "Waiting for data");
  }

  // Scale: 11 cells, 10 at the left, a wider gap between the bands.
  const int cell_w = (w - 2 * MARGIN - 8 * CELL_GAP - 2 * BAND_GAP) / SCALE_CELLS;
  const int scale_w = SCALE_CELLS * cell_w + 8 * CELL_GAP + 2 * BAND_GAP;
  int x = (w - scale_w) / 2;
  int band_x[3] = {};
  int band_end[3] = {};
  u8g2_SetFont(&renderer, u8g2_font_helvB08_tf);
  for (int s = 10; s >= 0; --s) {
    const int band = score_band(s);
    if (s == 10 || s == 7 || s == 3) {
      band_x[band] = x;
    }
    char n[4];
    std::snprintf(n, sizeof(n), "%d", s);
    if (s == score) {
      u8g2_DrawBox(&renderer, x, CELL_Y, cell_w, CELL_H);
      u8g2_SetDrawColor(&renderer, PAPER);
      text_centre(renderer, x + cell_w / 2, CELL_Y + 11, n);
      u8g2_SetDrawColor(&renderer, INK);
    } else {
      u8g2_DrawFrame(&renderer, x, CELL_Y, cell_w, CELL_H);
      text_centre(renderer, x + cell_w / 2, CELL_Y + 11, n);
    }
    x += cell_w;
    band_end[band] = x;
    x += (s == 8 || s == 4) ? BAND_GAP : CELL_GAP;
  }
  static constexpr const char *BAND_NAMES[3] = {"GOOD", "MODERATE", "UNHEALTHY"};
  u8g2_SetFont(&renderer, u8g2_font_helvR08_tr);
  for (int b = 0; b < 3; ++b) {
    text_centre(renderer, (band_x[b] + band_end[b]) / 2, CELL_Y + CELL_H + 10, BAND_NAMES[b]);
  }

  u8g2_DrawBox(&renderer, MARGIN, RULE_Y, w - 2 * MARGIN, 1);
  char dominant[32] = "Dominant: -";
  if (score >= 0) {
    std::snprintf(dominant, sizeof(dominant), "Dominant: %s",
                  dominant_names(score_data.pm25, score_data.co2));
  }
  char pm[12] = "-";
  char co2[12] = "-";
  if (score_data.pm25 >= 0) {
    std::snprintf(pm, sizeof(pm), "%d", score_data.pm25);
  }
  if (score_data.co2 >= 0) {
    std::snprintf(co2, sizeof(co2), "%d", score_data.co2);
  }
  char parts[40];
  std::snprintf(parts, sizeof(parts), "PM2.5 %s   CO2 %s", pm, co2);
  u8g2_SetFont(&renderer, u8g2_font_helvB08_tf);
  text(renderer, MARGIN, FOOT_BASE, dominant);
  text_right(renderer, w - MARGIN, FOOT_BASE, parts);
}

void draw_glance_screen(u8g2_t &renderer, const DisplayValues &values) {
  constexpr int VALUE_BASE = 92;
  constexpr int LABEL_BASE = 58; // name top level with the top of a 58 px figure
  begin(renderer);
  view_marks(renderer, values);
  if (values.style.simple) {
    draw_glance_simple(renderer, values);
    return;
  }
  const Measures &m = values.readings;
  const bool co2 = values.screen == Screen::Co2Glance;
  const char *label = co2 ? "CO2" : "PM2.5";
  const char *unit = co2 ? "ppm" : pm25_unit(values.style.us_aqi);
  const bool valid = co2 ? m.co2.is_valid() : m.pm_a.is_pm_25_valid();
  char value[16];
  if (co2) {
    format_int(value, sizeof(value), m.co2.is_valid(), static_cast<float>(m.co2.co2));
  } else {
    format_pm25(value, sizeof(value), m.pm_a, values.style.us_aqi);
  }

  u8g2_SetFont(&renderer, u8g2_font_logisoso24_tr);
  const int label_w = text_width(renderer, label);
  text(renderer, MARGIN, LABEL_BASE, label);
  u8g2_SetFont(&renderer, u8g2_font_helvB12_tf);
  const int unit_w = text_width(renderer, unit);
  text(renderer, MARGIN, VALUE_BASE, unit);

  const int w = width(renderer);
  const int area_x = MARGIN + (label_w > unit_w ? label_w : unit_w) + 8;
  const int area_cx = area_x + (w - MARGIN - area_x) / 2;
  u8g2_SetFont(&renderer, u8g2_font_logisoso58_tn);
  if (text_width(renderer, value) > w - MARGIN - area_x) {
    u8g2_SetFont(&renderer, u8g2_font_logisoso38_tn);
  }
  text_centre(renderer, area_cx, VALUE_BASE, value);

  const auto *glance = std::get_if<GlanceData>(&values.data);
  const char *level_text = glance != nullptr ? glance->level : "";
  if (!valid || level_text[0] == '\0') {
    u8g2_DrawBox(&renderer, MARGIN, GLANCE_FOOT_Y, w - 2 * MARGIN, 2);
    return;
  }
  // Level name in capitals. Light theme: in paper colour on a filled band.
  // Dark theme: under a rule, without a band.
  char level[24];
  to_upper(level, sizeof(level), level_text);
  if (values.style.dark) {
    u8g2_DrawBox(&renderer, MARGIN, GLANCE_FOOT_Y, w - 2 * MARGIN, 2);
  } else {
    u8g2_DrawBox(&renderer, 0, GLANCE_FOOT_Y, w, height(renderer) - GLANCE_FOOT_Y);
    u8g2_SetDrawColor(&renderer, PAPER);
  }
  u8g2_SetFont(&renderer, u8g2_font_helvB12_tf);
  // A name wider than the value area is centred on the panel instead.
  const int level_cx = text_width(renderer, level) > w - MARGIN - area_x ? w / 2 : area_cx;
  text_centre(renderer, level_cx, height(renderer) - 6, level);
  u8g2_SetDrawColor(&renderer, INK);
}

void draw_trend_screen(u8g2_t &renderer, const DisplayValues &values) {
  constexpr int LABEL_BASE = HOME_TOP + 18;
  constexpr int X0 = 30;
  constexpr int Y0 = LABEL_BASE + 6;
  constexpr int Y1 = 109; // axis 2 px above the time labels
  constexpr int TICKS = 5;
  begin(renderer);
  view_marks(renderer, values);
  const Plot &plot = plot_of(values);
  float lo = 0;
  float hi = 0;
  const bool have_data = plot_range(plot, lo, hi);
  trend_header(renderer, LABEL_BASE, values, have_data, lo, hi);

  const int w = width(renderer);
  const int h = height(renderer);
  const int x1 = w - MARGIN - 1;
  u8g2_DrawVLine(&renderer, X0, Y0, Y1 - Y0 + 1);
  u8g2_DrawHLine(&renderer, X0, Y1, x1 - X0 + 1);
  for (int x = X0 + 4; x <= x1; x += 4) {
    u8g2_DrawPixel(&renderer, x, Y0);
    u8g2_DrawPixel(&renderer, x, (Y0 + Y1) / 2);
  }
  u8g2_SetFont(&renderer, u8g2_font_helvR08_tr);
  for (int i = 0; i < TICKS; ++i) {
    const int x = X0 + i * (x1 - X0) / (TICKS - 1);
    if (i == TICKS - 1) {
      text_right(renderer, x, h - 2, "now");
      continue;
    }
    char tick[12];
    format_time_ago(tick, sizeof(tick), plot.span_min * (TICKS - 1 - i) / (TICKS - 1));
    if (i == 0) {
      text(renderer, x, h - 2, tick);
      continue;
    }
    u8g2_DrawVLine(&renderer, x, Y1 - 3, 3);
    for (int y = Y0 + 4; y < Y1 - 3; y += 4) {
      u8g2_DrawPixel(&renderer, x, y);
    }
    text_centre(renderer, x, h - 2, tick);
  }

  if (!have_data) {
    u8g2_SetFont(&renderer, u8g2_font_helvB12_tf);
    text_centre(renderer, (X0 + x1) / 2, (Y0 + Y1) / 2 + 5, "Collecting data");
    return;
  }
  // Axis limits: the range rounded out to multiples of the axis step.
  const float step = plot.axis_step;
  const float axis_lo = std::floor(lo / step) * step;
  float axis_hi = std::ceil(hi / step) * step;
  if (axis_hi - axis_lo < step) {
    axis_hi = axis_lo + step;
  }
  char limit[16];
  std::snprintf(limit, sizeof(limit), "%.0f", static_cast<double>(axis_hi));
  text_right(renderer, X0 - 3, Y0 + 7, limit);
  std::snprintf(limit, sizeof(limit), "%.0f", static_cast<double>(axis_lo));
  text_right(renderer, X0 - 3, Y1, limit);

  const float x_step = static_cast<float>(x1 - X0 - 2) / (Plot::POINTS - 1);
  const float y_scale = static_cast<float>(Y1 - 2 - Y0) / (axis_hi - axis_lo);
  plot_line(renderer, plot, x1, x_step, Y1 - 2, axis_lo, y_scale);
}

void draw_system_screen(u8g2_t &renderer, const DisplayValues &values) {
  constexpr int FIRST_BASE = HOME_TOP + 12;
  constexpr int ROW_H = 15;
  constexpr int ROWS = 6;
  begin(renderer);
  view_marks(renderer, values);
  char uptime[24];
  const auto *system = std::get_if<SystemData>(&values.data);
  const SystemData empty_system;
  const SystemData &data = system != nullptr ? *system : empty_system;
  format_uptime(uptime, sizeof(uptime), data.uptime_min);
  const DeviceInfo &device = data.device;
  const char *const rows[ROWS][2] = {
      {"S/N", device.serial}, {"Model", device.model},           {"Firmware", device.firmware},
      {"Uptime", uptime},     {"Last reset", device.last_reset}, {"Sensors", data.sensors},
  };
  const int w = width(renderer);
  for (int i = 0; i < ROWS; ++i) {
    const int base = FIRST_BASE + i * ROW_H;
    u8g2_SetFont(&renderer, u8g2_font_helvR08_tr);
    const int label_w = text_width(renderer, rows[i][0]);
    text(renderer, MARGIN, base, rows[i][0]);
    u8g2_SetFont(&renderer, u8g2_font_helvB08_tf);
    const char *value = rows[i][1][0] != '\0' ? rows[i][1] : "-";
    const int value_w = text_width(renderer, value);
    text_right(renderer, w - MARGIN, base, value);
    // Dot leader from the label to the value.
    for (int x = MARGIN + label_w + 6; x <= w - MARGIN - value_w - 6; x += 3) {
      u8g2_DrawPixel(&renderer, x, base);
    }
  }
}

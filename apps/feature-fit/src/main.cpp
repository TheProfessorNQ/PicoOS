#include "document.hpp"
#include "import.hpp"
#include "text.hpp"
#include <calc/cpp.hpp>
#include <calc/data_grid.hpp>
#include <calc/ui.hpp>

namespace {
using namespace feature;
using namespace calc::ui;
constexpr CalcColor bg = CALC_COLOR_RGB(8, 13, 24),
                    ink = CALC_COLOR_RGB(232, 241, 248),
                    blue = CALC_COLOR_RGB(62, 175, 255),
                    gold = CALC_COLOR_RGB(255, 188, 75);
constexpr Style theme{ink,
                      CALC_COLOR_RGB(20, 30, 48),
                      CALC_COLOR_RGB(65, 86, 110),
                      blue,
                      CALC_COLOR_RGB(145, 166, 185),
                      bg,
                      gold,
                      1,
                      3};
constexpr auto label_style = [] {
  auto s = theme;
  s.background = bg;
  s.padding = 0;
  return s;
}();
constexpr auto title_style = [] {
  auto s = label_style;
  s.foreground = CALC_COLOR_RGB(255, 112, 8);
  s.text_scale = 2;
  return s;
}();
Document doc;
Engine engine;
Fits fits;
volatile unsigned initialized_anchor = 1;
constexpr int gw = 304, gh = 112;
std::array<std::uint8_t, gw * gh / 2> pixels;
constexpr std::array<CalcColor, 5> palette{bg, CALC_COLOR_RGB(40, 58, 77), blue,
                                           gold, ink};
struct Plot : Control {
  const Result *fit{};
  double yaw = .6, pitch = .45;
  mutable double scale{}, ox{}, oy{};
  Plot() : Control(50, {8, 30, gw, gh}, theme) {}
  bool focusable() const { return false; }
  Action handle(const CalcInputEvent &) const { return Action::ignored; }
  Vec project(Vec p) const {
    if (!doc.three)
      return p;
    const double x = p.x * math::cos(yaw) - p.y * math::sin(yaw),
                 y = p.x * math::sin(yaw) + p.y * math::cos(yaw);
    return {x, y * math::cos(pitch) - p.z * math::sin(pitch), 0};
  }
  static void pixel(int x, int y, unsigned color) {
    if (x < 0 || y < 0 || x >= gw || y >= gh)
      return;
    const auto i = static_cast<std::size_t>(y * gw + x);
    auto &b = pixels[i / 2];
    b = static_cast<std::uint8_t>(i % 2 ? (b & 0xf0U) | color
                                        : (b & 15U) | (color << 4));
  }
  void line(Vec a, Vec b, unsigned color) const {
    a = project(a);
    b = project(b);
    int x = static_cast<int>((a.x - ox) * scale + gw / 2),
        y = static_cast<int>(gh / 2 - (a.y - oy) * scale);
    const int xx = static_cast<int>((b.x - ox) * scale + gw / 2),
              yy = static_cast<int>(gh / 2 - (b.y - oy) * scale);
    const int dx = math::abs(xx - x), sx = x < xx ? 1 : -1,
              dy = -math::abs(yy - y), sy = y < yy ? 1 : -1;
    int error = dx + dy;
    for (unsigned guard = 0; guard < 2000; ++guard) {
      pixel(x, y, color);
      if (x == xx && y == yy)
        break;
      const auto e = 2 * error;
      if (e >= dy) {
        error += dy;
        x += sx;
      }
      if (e <= dx) {
        error += dx;
        y += sy;
      }
    }
  }
  CalcResult draw(const calc::sdk::Canvas &c) const {
    if (!fit || !fit->valid)
      return CALC_OK;
    std::fill(pixels.begin(), pixels.end(), std::uint8_t{0});
    // Center projection before raster conversion, retaining accuracy at large
    // offsets.
    const auto center3 = center(fit->p);
    const auto cp = project(center3);
    ox = cp.x;
    oy = cp.y;
    double sx = 1e-6, sy = 1e-6;
    for (std::size_t i = 0; i < doc.count; ++i) {
      auto v = project(doc.points[i]);
      sx = std::max(sx, math::abs(v.x - ox));
      sy = std::max(sy, math::abs(v.y - oy));
    }
    double radius = 0;
    if (fit->kind != Kind::line2 && fit->kind != Kind::line3 &&
        fit->kind != Kind::plane)
      radius = std::max(fit->p[3], fit->p[4]);
    if (doc.three) {
      sx = std::max(sx, radius);
      sy = std::max(sy, radius);
    }
    scale = std::min((gw - 24) / (2 * sx), (gh - 24) / (2 * sy));
    const auto &p = fit->p;
    const Vec d = direction(p);
    const Vec u = unit(
                  cross(d, math::abs(d.z) < .8 ? Vec{0, 0, 1} : Vec{0, 1, 0})),
              v = cross(d, u);
    const auto local = [&](double x, double y) {
      return center3 + Vec{x * math::cos(p[5]) - y * math::sin(p[5]),
                           x * math::sin(p[5]) + y * math::cos(p[5]), 0};
    };
    if (fit->kind == Kind::line2 || fit->kind == Kind::line3)
      line(center3 - d * (fit->span * .6), center3 + d * (fit->span * .6), 2);
    else if (fit->kind == Kind::plane) {
      double size{};
      for (std::size_t i = 0; i < doc.count; ++i)
        size = std::max(size, norm(doc.points[i] - center3));
      for (int i = -2; i <= 2; ++i) {
        line(center3 + u * (size * i / 2.) - v * size,
             center3 + u * (size * i / 2.) + v * size, 2);
        line(center3 + v * (size * i / 2.) - u * size,
             center3 + v * (size * i / 2.) + u * size, 2);
      }
    } else if (fit->kind == Kind::flat_slot) {
      line(local(-p[3], -p[4]), local(p[3], -p[4]), 2);
      line(local(p[3], -p[4]), local(p[3], p[4]), 2);
      line(local(p[3], p[4]), local(-p[3], p[4]), 2);
      line(local(-p[3], p[4]), local(-p[3], -p[4]), 2);
    } else if (fit->kind == Kind::sphere || fit->kind == Kind::cylinder) {
      for (unsigned ring = 0; ring < 3; ++ring) {
        Vec before{};
        for (unsigned i = 0; i <= 96; ++i) {
          const double t = 2 * pi * i / 96;
          Vec at{};
          if (fit->kind == Kind::sphere) {
            Vec a = ring == 0   ? Vec{1, 0, 0}
                    : ring == 1 ? Vec{1, 0, 0}
                                : Vec{0, 1, 0};
            Vec b = ring == 0 ? Vec{0, 1, 0} : Vec{0, 0, 1};
            at = center3 + (a * math::cos(t) + b * math::sin(t)) * p[3];
          } else
            at = center3 +
                 d * (fit->span * (static_cast<double>(ring) - 1) * .5) +
                 (u * math::cos(t) + v * math::sin(t)) * p[3];
          if (i)
            line(before, at, 2);
          before = at;
        }
      }
      if (fit->kind == Kind::cylinder)
        for (unsigned i = 0; i < 4; ++i) {
          const Vec r =
              (u * math::cos(i * pi / 2) + v * math::sin(i * pi / 2)) * p[3];
          line(center3 + r - d * (fit->span * .5),
               center3 + r + d * (fit->span * .5), 2);
        }
    } else {
      Vec before{};
      for (unsigned i = 0; i <= 128; ++i) {
        const double t = 2 * pi * i / 128;
        double x{}, y{};
        if (fit->kind == Kind::round_slot) {
          x = (math::cos(t) >= 0 ? 1 : -1) * (p[3] - p[4]) +
              p[4] * math::cos(t);
          y = p[4] * math::sin(t);
        } else {
          x = p[3] * math::cos(t);
          y = (fit->kind == Kind::circle ? p[3] : p[4]) * math::sin(t);
        }
        const auto at = local(x, y);
        if (i)
          line(before, at, 2);
        before = at;
      }
    }
    for (std::size_t i = 0; i < doc.count; ++i) {
      const auto a = project(doc.points[i]);
      const int x = static_cast<int>((a.x - ox) * scale + gw / 2),
                y = static_cast<int>(gh / 2 - (a.y - oy) * scale);
      for (int dxy = -2; dxy <= 2; ++dxy) {
        pixel(x + dxy, y, 3);
        pixel(x, y + dxy, 3);
      }
    }
    for (int i = -3; i <= 3; ++i) {
      pixel(gw / 2 + i, gh / 2, 4);
      pixel(gw / 2, gh / 2 + i, 4);
    }
    auto r = c.indexed4(x(), y(), gw, gh, palette, pixels);
    if (r == CALC_OK)
      r = c.text(12, 34, doc.three ? "3D orthographic" : "X right / Y up", ink);
    Text<80> dimensions;
    if (fit->kind == Kind::circle || fit->kind == Kind::sphere ||
        fit->kind == Kind::cylinder) {
      dimensions.add("⌀ ");
      dimensions.number(2 * p[3]);
    } else if (fit->kind == Kind::round_slot || fit->kind == Kind::flat_slot ||
               fit->kind == Kind::ellipse) {
      dimensions.add("L ");
      dimensions.number(2 * p[3]);
      dimensions.add("  W ");
      dimensions.number(2 * p[4]);
    } else if (fit->kind != Kind::plane) {
      dimensions.add("Span ");
      dimensions.number(fit->span);
    }
    if (dimensions.size) {
      dimensions.add(doc.inch ? " in" : " mm");
      if (r == CALC_OK)
        r = c.text(12, 132, dimensions.view(), ink);
    }
    return r;
  }
};
struct GridContext {
  Text<48> cell;
  bool *dirty{};
};
std::string_view read_cell(void *ptr, std::size_t row, std::size_t column) {
  auto &c = *static_cast<GridContext *>(ptr);
  c.cell = {};
  if (column == 0)
    c.cell.integer(row + 1);
  else if (row < doc.count) {
    const auto p = doc.points[row];
    c.cell.number(column == 1 ? p.x : column == 2 ? p.y : p.z);
  }
  return c.cell.view();
}
bool write_cell(void *ptr, std::size_t row, std::size_t column,
                std::string_view value) {
  auto &c = *static_cast<GridContext *>(ptr);
  double n{};
  if (row >= doc.count || column == 0 || !number(value, n))
    return false;
  if (column == 1)
    doc.points[row].x = n;
  else if (column == 2)
    doc.points[row].y = n;
  else
    doc.points[row].z = n;
  *c.dirty = true;
  return true;
}
struct Progress {
  const CalcApi *api;
  calc::sdk::Canvas *canvas;
  bool exit{};
};
bool yield_fit(void *ptr) {
  auto &s = *static_cast<Progress *>(ptr);
  CalcInputEvent e{};
  e.struct_size = sizeof(e);
  const auto r = s.api->input->poll_event(s.api->input->context, &e);
  if (r == CALC_ERROR_EXIT_REQUESTED) {
    s.exit = true;
    return false;
  }
  if (r != CALC_OK && r != CALC_ERROR_WOULD_BLOCK)
    return false;
  return !(r == CALC_OK && e.type == CALC_INPUT_EVENT_KEY_DOWN &&
           e.key == CALC_KEY_BACK);
}
} // namespace

extern "C" CALC_APP_EXPORT CalcResult calc_main(const CalcApi *api,
                                                const CalcLaunchInfo *launch) {
  if (!launch ||
      !calc::sdk::compatible(api,
                             CALC_CAPABILITY_DISPLAY | CALC_CAPABILITY_INPUT |
                                 CALC_CAPABILITY_FILES,
                             28))
    return CALC_ERROR_INCOMPATIBLE_ABI;
  (void)initialized_anchor;
  doc = {};
  fits = {};
  bool dirty = false;
  std::uint32_t id = 0, page_start = 1;
  unsigned page = 0;
  bool full = true, discard = false;
  std::uint64_t pending_discard{};
  calc::sdk::Canvas canvas(api->display);
  Store store(api->files);
  const auto storage = store.init();
  Label title(1, {8, 4, 204, 18}, "FEATURE FIT / 2D", title_style);
  Button csv_button(13, {218, 2, 94, 22}, "F7 CSV", theme);
  Label name_label(2, {8, 29, 60, 22}, "Name", label_style);
  TextBox<31> name(3, {68, 28, 244, 22}, "Feature name", theme);
  ComboBox units(4, {8, 56, 64, 24}, theme), type(5, {80, 56, 232, 24}, theme);
  constexpr std::array<std::string_view, 2> unit_names{"mm", "in"};
  units.set_items(unit_names);
  std::array<std::string_view, 6> type_names{};
  std::array<Kind, 6> kinds{};
  DataGrid<31> grid(6, {8, 86, 304, 145}, theme);
  std::array<DataGridColumn, 4> columns{{{"#", 30, false, true},
                                         {"X", 128, true, true},
                                         {"Y", 128, true, true},
                                         {"Z", 128, true, true}}};
  GridContext gc{{}, &dirty};
  Button add(7, {8, 238, 145, 24}, "F3 Add point", theme),
      remove(8, {160, 238, 152, 24}, "F4 Remove point", theme);
  Button fit(9, {8, 268, 94, 24}, "F1 Fit", theme),
      save(10, {110, 268, 94, 24}, "F2 Save", theme),
      library(11, {212, 268, 100, 24}, "F5 Library", theme);
  Label status(12, {8, 298, 304, 16},
               storage == CALC_OK ? "Enter XY points; Tab changes focus"
                                  : "Library unreadable; saving disabled",
               label_style);
  Form<13> edit;
  edit.add(title);
  edit.add(name_label);
  edit.add(name);
  edit.add(units);
  edit.add(type);
  edit.add(grid);
  edit.add(add);
  edit.add(remove);
  edit.add(fit);
  edit.add(save);
  edit.add(library);
  edit.add(status);
  edit.add(csv_button);
  Plot plot;
  ListBox methods_list(51, {8, 148, 304, 60}, theme);
  std::array<Text<96>, 3> method_text{};
  std::array<std::string_view, 3> method_views{};
  std::array<Text<128>, 7> lines{};
  Text<80> result_title;
  Label r0(52, {8, 213, 304, 11}, {}, label_style),
      r1(53, {8, 225, 304, 11}, {}, label_style),
      r2(54, {8, 237, 304, 11}, {}, label_style),
      r3(55, {8, 249, 304, 11}, {}, label_style),
      r4(56, {8, 261, 304, 11}, {}, label_style),
      r5(57, {8, 273, 304, 11}, {}, label_style),
      r6(58, {8, 285, 304, 11}, {}, label_style);
  std::array<Label *, 7> result_labels{&r0, &r1, &r2, &r3, &r4, &r5, &r6};
  Label result_hint(59, {8, 300, 304, 14},
                    "Esc: points  F3/F4: rotate  F6: guide", label_style);
  Form<11> results;
  results.add(title);
  results.add(plot);
  results.add(methods_list);
  for (auto *label : result_labels)
    results.add(*label);
  results.add(result_hint);
  ListBox saved(71, {8, 30, 304, 174}, theme);
  std::array<Text<80>, 8> saved_text{};
  std::array<std::string_view, 8> saved_views{};
  unsigned shown{};
  Button prev(72, {8, 212, 145, 24}, "F3 Previous", theme),
      next(73, {160, 212, 152, 24}, "F4 Next", theme),
      new2(74, {8, 244, 145, 24}, "F1 New 2D", theme),
      new3(75, {160, 244, 152, 24}, "F2 New 3D", theme),
      back(76, {8, 276, 304, 22}, "Esc: current feature", theme);
  Form<9> shelf;
  shelf.add(title);
  shelf.add(saved);
  shelf.add(prev);
  shelf.add(next);
  shelf.add(new2);
  shelf.add(new3);
  shelf.add(back);
  shelf.add(status);
  shelf.add(csv_button);
  ListBox guide(81, {8, 30, 304, 268}, theme);
  Form<2> help;
  help.add(title);
  help.add(guide);
  constexpr std::array<std::string_view, 22> help_lines{
      "POINTS / FITS",
      "New features default to 2D.",
      "Library: new 3D, browse saved features.",
      "256 points per feature; SD collection.",
      "F7 CSV imports from Shared SD or SMB.",
      "2/3 columns preset XY/XYZ; map extras.",
      "CSV creates new unsaved feature.",
      "Type is Auto or your explicit override.",
      "Units label coordinates; no conversion.",
      "Measure around all sides of a shape.",
      "3D cylinders need several axial levels.",
      "Least squares: perpendicular error^2.",
      "Least absolute: absolute error sum.",
      "Minimax: worst absolute point error.",
      "Iterative fits are LOCAL estimates.",
      "Form: signed residual max minus min.",
      "3D line form: 2 x worst radial error.",
      "No datum/tolerance/probe compensation.",
      "Plane ref: centroid projected to plane.",
      "Line/cylinder ref: sampled midspan.",
      "Esc cancels fitting; F10 exits app.",
      "Save changes before leaving the app."};
  guide.set_items(help_lines);
  unsigned help_parent{};
  auto setup = [&] {
    title.set_text(doc.three ? "FEATURE FIT / 3D" : "FEATURE FIT / 2D");
    (void)name.assign(doc.name.data());
    units.set_selected(doc.inch ? 1 : 0);
    unsigned n = 0;
    type_names[n] = "Auto";
    kinds[n++] = Kind::automatic;
    for (unsigned i = 1; i < 10; ++i)
      if (is3(static_cast<Kind>(i)) == doc.three) {
        type_names[n] = names[i];
        kinds[n++] = static_cast<Kind>(i);
      }
    type.set_items({type_names.data(), n});
    for (unsigned i = 0; i < n; ++i)
      if (kinds[i] == doc.requested)
        type.set_selected(i);
    grid.set_data(doc.count, {columns.data(), doc.three ? 4U : 3U},
                  {&gc, read_cell, write_cell, nullptr});
    edit.focus(doc.count ? 6 : 3);
  };
  auto commit = [&] {
    if (grid.editing()) {
      status.set_text("Enter commits the cell; Esc cancels it");
      return false;
    }
    if (name.text().empty()) {
      status.set_text("Give this feature a name");
      edit.focus(3);
      return false;
    }
    for (char c : name.text())
      if (c < 32 || c > 126) {
        status.set_text("Use printable ASCII in feature names");
        edit.focus(3);
        return false;
      }
    doc.name = {};
    std::copy(name.text().begin(), name.text().end(), doc.name.begin());
    doc.inch = units.selected_index() != 0;
    doc.requested = kinds[type.selected_index()];
    return true;
  };
  auto list_saved = [&] {
    shown = 0;
    Document read;
    for (unsigned i = 0;
         i < 8 && static_cast<std::uint64_t>(page_start) + i <= store.count;
         ++i) {
      auto &t = saved_text[i];
      t = {};
      t.integer(page_start + i);
      t.add("  ");
      const auto r = store.load(page_start + i, read);
      if (r == CALC_OK) {
        t.add(read.three ? "3D  " : "2D  ");
        t.add(read.name.data());
      } else
        t.add("Unreadable (preserved)");
      saved_views[i] = t.view();
      ++shown;
    }
    saved.set_items({saved_views.data(), shown});
    title.set_text("FEATURE LIBRARY");
    status.set_text(shown ? "Enter opens selected feature"
                          : "No saved features yet");
    shelf.focus(shown ? 71 : 74);
    page = 2;
    full = true;
  };
  auto display_result = [&] {
    const auto selected = methods_list.selected_index();
    const auto &r = fits.results[selected];
    result_title = {};
    result_title.add(doc.name.data());
    result_title.add(doc.three ? " / 3D" : " / 2D");
    title.set_text(result_title.view());
    plot.fit = &r;
    plot.invalidate();
    // Hide only floating-point roundoff at the fitted shape's scale, without
    // changing stored coordinates or the underlying computed results.
    const double floor = 1.5e-14 * std::max({r.span, math::abs(r.p[3]),
                                             math::abs(r.p[4]), 1e-12});
    const auto clean = [&](double value) {
      return math::abs(value) < floor ? 0. : value;
    };
    for (auto &line : lines)
      line = {};
    lines[0].add(r.kind == Kind::plane || r.kind == Kind::line2 ||
                         r.kind == Kind::line3
                     ? "Reference X "
                     : "Center X ");
    lines[0].number(clean(r.p[0]));
    lines[0].add("  Y ");
    lines[0].number(clean(r.p[1]));
    if (doc.three) {
      lines[1].add("Z ");
      lines[1].number(clean(r.p[2]));
      lines[1].add("  ");
    }
    lines[1].add("Angle ");
    lines[1].number(math::abs(r.p[5]) < 1e-13 ? 0 : r.p[5] * 180 / pi);
    lines[1].add("°");
    if (r.kind == Kind::plane || r.kind == Kind::line3 ||
        r.kind == Kind::cylinder) {
      const auto d = direction(r.p);
      lines[2].add(r.kind == Kind::plane ? "Normal " : "Axis ");
      lines[2].number(math::abs(d.x) < 1e-13 ? 0 : d.x);
      lines[2].add(", ");
      lines[2].number(math::abs(d.y) < 1e-13 ? 0 : d.y);
      lines[2].add(", ");
      lines[2].number(math::abs(d.z) < 1e-13 ? 0 : d.z);
    } else
      lines[2].add(names[static_cast<unsigned>(r.kind)]);
    if (r.kind == Kind::circle || r.kind == Kind::sphere ||
        r.kind == Kind::cylinder) {
      lines[3].add("⌀ ");
      lines[3].number(2 * r.p[3]);
      if (r.kind == Kind::cylinder) {
        lines[3].add("  Span ");
        lines[3].number(r.span);
      }
    } else if (r.kind == Kind::line2 || r.kind == Kind::line3) {
      lines[3].add("Sampled span ");
      lines[3].number(r.span);
    } else if (r.kind != Kind::plane) {
      lines[3].add("L ");
      lines[3].number(2 * r.p[3]);
      lines[3].add("  W ");
      lines[3].number(2 * r.p[4]);
    } else
      lines[3].add("Reference point, not a unique center");
    lines[4].add("RMS ");
    lines[4].number(clean(r.rms));
    lines[4].add("  Max ");
    lines[4].number(clean(r.maximum));
    lines[5].add("Form ");
    lines[5].number(clean(r.form));
    lines[5].add(doc.inch ? " in" : " mm");
    lines[5].add(r.converged ? "  Converged" : "  Iteration limit");
    lines[6].add("Guess: ");
    lines[6].add(names[static_cast<unsigned>(fits.suggested)]);
    lines[6].add(fits.ambiguous ? " (ambiguous)" : "");
    for (unsigned i = 0; i < 7; ++i)
      result_labels[i]->set_text(lines[i].view());
  };
  setup();
  Text<96> import_message;
  auto do_import = [&]() -> CalcResult {
    if (grid.editing()) {
      status.set_text("Commit or cancel the cell before import");
      return CALC_OK;
    }
    if (dirty && pending_discard != 13) {
      status.set_text("Unsaved: F2 Save or F7 again to replace");
      pending_discard = 13;
      return CALC_OK;
    }
    pending_discard = 0;
    import_message = {};
    const auto result = import_csv(api, theme, bg, import_message);
    full = true;
    if (result == CALC_ERROR_EXIT_REQUESTED)
      return result;
    if (result == CALC_OK) {
      import_stage.inch = units.selected_index() != 0;
      doc = import_stage;
      id = 0;
      dirty = true;
      page = 0;
      fits = {};
      setup();
      status.set_text("CSV imported; F1 Fit, F2 Save");
    } else
      status.set_text(import_message.view());
    return CALC_OK;
  };
  for (;;) {
    CalcResult r = CALC_OK;
    title.set_bounds({8, 4, (page == 0 || page == 2) ? 204U : 304U, 18});
    auto paint = [&](auto &form) {
      return full ? form.draw(canvas) : form.draw_updates(canvas, bg);
    };
    if (full)
      r = canvas.clear(bg);
    if (r == CALC_OK)
      r = page == 0   ? paint(edit)
          : page == 1 ? paint(results)
          : page == 2 ? paint(shelf)
                      : paint(help);
    full = false;
    if (r == CALC_OK)
      r = canvas.present();
    if (r != CALC_OK)
      return r == CALC_ERROR_EXIT_REQUESTED ? static_cast<CalcResult>(CALC_OK)
                                            : r;
    if (launch->flags & CALC_LAUNCH_FLAG_AUTOMATED_TEST)
      return CALC_OK;
    CalcInputEvent event{};
    event.struct_size = sizeof(event);
    r = api->input->poll_event(api->input->context, &event);
    if (r == CALC_ERROR_EXIT_REQUESTED)
      return CALC_OK;
    if (r == CALC_ERROR_WOULD_BLOCK) {
      api->core->sleep_milliseconds(api->core->context, 10);
      continue;
    }
    if (r != CALC_OK)
      return r;
    const bool key = event.type == CALC_INPUT_EVENT_KEY_DOWN;
    if ((page == 0 || page == 2) && key && event.key == CALC_KEY_FUNCTION_7) {
      if (do_import() == CALC_ERROR_EXIT_REQUESTED)
        return CALC_OK;
      continue;
    }
    if (key && event.key == CALC_KEY_FUNCTION_6) {
      help_parent = page;
      page = 3;
      full = true;
      title.set_text("FEATURE FIT GUIDE");
      continue;
    }
    if (page == 3) {
      const auto a = help.handle(event);
      if (a.action == Action::cancelled) {
        page = help_parent;
        title.set_text(page == 2   ? "FEATURE LIBRARY"
                       : doc.three ? "FEATURE FIT / 3D"
                                   : "FEATURE FIT / 2D");
        full = true;
      }
      continue;
    }
    if (page == 1) {
      if (key && (event.key == CALC_KEY_FUNCTION_3 ||
                  event.key == CALC_KEY_FUNCTION_4)) {
        if (doc.three) {
          if (event.key == CALC_KEY_FUNCTION_3)
            plot.yaw += pi / 12;
          else
            plot.pitch += pi / 12;
          plot.invalidate();
        }
        continue;
      }
      const auto old = methods_list.selected_index();
      auto a = results.handle(event);
      if (a.action == Action::cancelled) {
        page = 0;
        full = true;
        setup();
      } else if (old != methods_list.selected_index())
        display_result();
      continue;
    }
    if (page == 2) {
      auto a = shelf.handle(event);
      unsigned action = a.action == Action::activated ? a.control_id : 0;
      if (action == 13) {
        if (do_import() == CALC_ERROR_EXIT_REQUESTED)
          return CALC_OK;
        continue;
      }
      if (key) {
        if (event.key == CALC_KEY_MENU)
          action = 74;
        if (event.key == CALC_KEY_FUNCTION_2)
          action = 75;
        if (event.key == CALC_KEY_FUNCTION_3)
          action = 72;
        if (event.key == CALC_KEY_FUNCTION_4)
          action = 73;
      }
      if (a.action == Action::cancelled || action == 76) {
        pending_discard = 0;
        page = 0;
        full = true;
        title.set_text(doc.three ? "FEATURE FIT / 3D" : "FEATURE FIT / 2D");
        continue;
      }
      if (action == 72) {
        if (page_start > 8)
          page_start -= 8;
        list_saved();
        continue;
      }
      if (action == 73) {
        if (static_cast<std::uint64_t>(page_start) + 8 <= store.count)
          page_start += 8;
        list_saved();
        continue;
      }
      if (action == 71 || action == 74 || action == 75) {
        const auto intent =
            (static_cast<std::uint64_t>(action) << 32U) |
            (action == 71 ? page_start + static_cast<std::uint32_t>(
                                             saved.selected_index())
                          : 0U);
        if (dirty && pending_discard != intent) {
          status.set_text("Unsaved: repeat action to discard");
          pending_discard = intent;
          continue;
        }
        pending_discard = 0;
        if (action == 71) {
          Document loaded;
          const auto selected =
              page_start + static_cast<std::uint32_t>(saved.selected_index());
          if (store.load(selected, loaded) != CALC_OK) {
            status.set_text("Cannot open; saved data preserved");
            continue;
          }
          doc = loaded;
          id = selected;
        } else {
          doc = {};
          doc.three = action == 75;
          id = 0;
        }
        dirty = discard = false;
        page = 0;
        full = true;
        status.set_text("F6 Guide | F1 fits committed points");
        setup();
      }
      continue;
    }
    const bool shortcut = key && (event.key == CALC_KEY_MENU ||
                                  (event.key >= CALC_KEY_FUNCTION_2 &&
                                   event.key <= CALC_KEY_FUNCTION_5));
    auto a = shortcut ? EventResult{} : edit.handle(event);
    if (a.action == Action::changed)
      dirty = true;
    if (a.action != Action::ignored && a.action != Action::cancelled)
      discard = false;
    unsigned action = a.action == Action::activated ? a.control_id : 0;
    if (action == 13) {
      if (do_import() == CALC_ERROR_EXIT_REQUESTED)
        return CALC_OK;
      continue;
    }
    if (key) {
      if (event.key == CALC_KEY_MENU)
        action = 9;
      if (event.key == CALC_KEY_FUNCTION_2)
        action = 10;
      if (event.key == CALC_KEY_FUNCTION_3)
        action = 7;
      if (event.key == CALC_KEY_FUNCTION_4)
        action = 8;
      if (event.key == CALC_KEY_FUNCTION_5)
        action = 11;
    }
    if (a.action == Action::cancelled) {
      if (dirty && !discard) {
        status.set_text("Unsaved: F2 Save or Esc again to exit");
        discard = true;
      } else
        return CALC_OK;
      continue;
    }
    if (action == 11) {
      list_saved();
      continue;
    }
    if ((action == 7 || action == 8 || action == 9 || action == 10) &&
        grid.editing()) {
      status.set_text("Enter commits the cell; Esc cancels it");
      continue;
    }
    if (action == 7) {
      if (doc.count == max_points) {
        status.set_text("256-point feature limit reached");
        continue;
      }
      doc.points[doc.count++] = {};
      grid.set_row_count(doc.count);
      grid.select_cell({doc.count - 1, 1});
      edit.focus(6);
      dirty = true;
      status.set_text("Type X, Enter; Right to Y / Z");
    }
    if (action == 8 && doc.count) {
      const auto row = grid.selected_cell().row;
      for (std::size_t i = row + 1; i < doc.count; ++i)
        doc.points[i - 1] = doc.points[i];
      --doc.count;
      grid.set_row_count(doc.count);
      dirty = true;
      status.set_text("Point removed; save to keep changes");
    }
    if (action == 10 && commit()) {
      const auto result = store.save(id, doc);
      if (result == CALC_OK) {
        dirty = false;
        status.set_text("Feature saved");
      } else
        status.set_text("SAVE FAILED; current feature retained");
    }
    if (action == 9 && commit()) {
      status.set_text("Fitting... Esc cancels; F10 exits");
      (void)edit.draw_updates(canvas, bg);
      (void)canvas.present();
      Progress p{api, &canvas, false};
      Context context{yield_fit, &p};
      fits = engine.run({doc.points.data(), doc.count}, doc.three,
                        doc.requested, context);
      if (p.exit)
        return CALC_OK;
      if (fits.cancelled) {
        status.set_text("Fit cancelled; points retained");
        continue;
      }
      if (fits.error) {
        status.set_text(fits.error);
        continue;
      }
      for (unsigned i = 0; i < 3; ++i) {
        method_text[i] = {};
        method_text[i].add(methods[i]);
        method_text[i].add("  RMS ");
        const auto &method_result = fits.results[i];
        const double floor =
            1.5e-14 *
            std::max({method_result.span, math::abs(method_result.p[3]),
                      math::abs(method_result.p[4]), 1e-12});
        method_text[i].number(method_result.rms < floor ? 0
                                                        : method_result.rms);
        method_views[i] = method_text[i].view();
      }
      methods_list.set_items(method_views);
      status.set_text("Fit complete; F1 recalculates changed points");
      methods_list.set_selected(0);
      results.focus(51);
      display_result();
      page = 1;
      full = true;
    }
  }
}

#include "../../apps/feature-fit/src/csv.hpp"
#include "../../apps/feature-fit/src/document.hpp"
#include "../../apps/feature-fit/src/text.hpp"
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace feature;
static void require(bool ok, const char *why) {
  if (!ok)
    throw std::runtime_error(why);
}
static bool near(double a, double b, double eps = 1e-5) {
  return std::abs(a - b) < eps;
}
static Fits run(std::span<const Vec> p, bool three, Kind k) {
  Engine e;
  Context c;
  return e.run(p, three, k, c);
}
static Vec turn(Vec v) {
  const Vec d = unit(Vec{1, 2, 3}), u = unit(cross(d, Vec{0, 0, 1})),
            w = cross(d, u);
  return Vec{12, -8, 5} + u * v.x + w * v.y + d * v.z;
}
static void csv_checks() {
  auto inspect_text = [](std::string_view s, csv::Info &info, Text<96> &msg) {
    std::size_t i = 0;
    msg = {};
    return csv::inspect(
        [&]() {
          return i < s.size() ? static_cast<unsigned char>(s[i++]) : -1;
        },
        info, msg);
  };
  auto load_text = [](std::string_view s, const csv::Info &info,
                      csv::Mapping mapping, Document &d, Text<96> &msg) {
    std::size_t i = 0;
    msg = {};
    return csv::load(
        [&]() {
          return i < s.size() ? static_cast<unsigned char>(s[i++]) : -1;
        },
        info, mapping, d, msg);
  };
  csv::Info info;
  Text<96> msg;
  Document d;
  std::string_view xy = "\xef\xbb\xbfX,Y\r\n1.25,-2\r\n\r\n 3 , 4e-2\r\n";
  require(inspect_text(xy, info, msg) && info.mapping.header &&
              !info.mapping.three,
          "CSV BOM header XY detection");
  require(load_text(xy, info, info.mapping, d, msg) && d.count == 2 &&
              !d.three && d.points[0].y == -2 && near(d.points[1].y, .04),
          "CSV XY values");
  const std::string_view xyz = "1,2,3\n4,5,6";
  require(inspect_text(xyz, info, msg) && !info.mapping.header &&
              info.mapping.three &&
              load_text(xyz, info, info.mapping, d, msg) && d.points[1].z == 6,
          "CSV no header XYZ detection");
  const std::string_view wide =
      "Name,Z,X,Y,Note\n\"A, B\",3,1,2,\"some\ntext\"\n\"C\"\"D\",6,4,5,ok\n";
  require(inspect_text(wide, info, msg) && info.columns == 5,
          "CSV quoted comma newline escaped quote");
  csv::Mapping m{2, 3, 1, true, true};
  require(load_text(wide, info, m, d, msg) && d.points[0].x == 1 &&
              d.points[0].y == 2 && d.points[0].z == 3,
          "CSV arbitrary mapping excludes nonnumeric columns");
  m.three = false;
  require(load_text(wide, info, m, d, msg) && !d.three && d.points[0].z == 0,
          "CSV wider file can map 2D");
  m.y = m.x;
  require(!load_text(wide, info, m, d, msg), "CSV duplicate mapping rejected");
  for (auto s :
       {"1,2\n3,4,5", "\"unclosed,2", "1,\"2\"oops", "\n\r\n", "single"})
    require(!inspect_text(s, info, msg), "CSV malformed structure rejected");
  for (auto s : {"1,2\n3,NaN", "1,2\n3,", "1,2\n3,1e10"}) {
    require(inspect_text(s, info, msg),
            "CSV numeric validation deferred to mapping");
    require(!load_text(s, info, info.mapping, d, msg) &&
                msg.view().find("Row 2") != std::string_view::npos,
            "CSV invalid numeric row reported");
  }
  std::string many = "X,Y\n";
  for (unsigned i = 0; i < 256; ++i)
    many += "1,2\n";
  require(inspect_text(many, info, msg) &&
              load_text(many, info, info.mapping, d, msg) && d.count == 256,
          "CSV 256 points supported");
  many += "3,4\n";
  require(!inspect_text(many, info, msg),
          "CSV over capacity rejected without truncation");
  std::string columns;
  for (unsigned i = 0; i < 33; ++i)
    columns += (i ? ",1" : "1");
  require(!inspect_text(columns, info, msg), "CSV column bound");
  require(!inspect_text(std::string(128, 'a') + ",Y", info, msg),
          "CSV field bound");
}
int main() {
  try {
    csv_checks();
    std::array<Vec, 96> p{};
    for (unsigned i = 0; i < 32; ++i) {
      double t = 2 * pi * i / 32;
      p[i] = {10000 + 5 * std::cos(t), -9000 + 5 * std::sin(t), 0};
    }
    auto circle = run({p.data(), 32}, false, Kind::automatic);
    require(!circle.error && circle.suggested == Kind::circle, "auto circle");
    for (auto r : circle.results)
      require(near(r.p[0], 10000) && near(r.p[1], -9000) && near(r.p[3], 5) &&
                  r.rms < 1e-6,
              "circle geometry across methods");
    for (unsigned i = 0; i < 32; ++i) {
      double t = 2 * pi * i / 32;
      const double x = 8 * std::cos(t), y = 3 * std::sin(t);
      p[i] = {7 + x * std::cos(.7) - y * std::sin(.7),
              -2 + x * std::sin(.7) + y * std::cos(.7), 0};
    }
    auto ellipse = run({p.data(), 32}, false, Kind::automatic);
    require(!ellipse.error && ellipse.suggested == Kind::ellipse,
            "auto ellipse");
    require(near(ellipse.results[0].p[3], 8) &&
                near(ellipse.results[0].p[4], 3) &&
                ellipse.results[0].rms < 1e-6,
            "ellipse orthogonal fit");
    require(near(ellipse_distance(0, 0, 8, 3), -3) &&
                near(ellipse_distance(0, 4, 8, 3), 1) &&
                near(ellipse_distance(9, 0, 8, 3), 1),
            "ellipse inside/outside/axis distances");
    for (auto k : {Kind::round_slot, Kind::flat_slot}) {
      unsigned n = 0;
      if (k == Kind::round_slot) {
        for (unsigned i = 0; i < 40; ++i) {
          double t = 2 * pi * i / 40;
          p[n++] = {(std::cos(t) >= 0 ? 5. : -5.) + 2 * std::cos(t),
                    2 * std::sin(t), 0};
        }
        for (unsigned i = 0; i < 11; ++i) {
          p[n++] = {-5. + i, 2, 0};
          p[n++] = {-5. + i, -2, 0};
        }
      } else
        for (unsigned i = 0; i < 11; ++i) {
          double t = static_cast<double>(i) / 10;
          p[n++] = {-7 + 14 * t, -2, 0};
          p[n++] = {-7 + 14 * t, 2, 0};
          p[n++] = {-7, -2 + 4 * t, 0};
          p[n++] = {7, -2 + 4 * t, 0};
        }
      for (unsigned i = 0; i < n; ++i) {
        auto q = p[i];
        p[i] = {3 + q.x * std::cos(.4) - q.y * std::sin(.4),
                6 + q.x * std::sin(.4) + q.y * std::cos(.4), 0};
      }
      auto f = run({p.data(), n}, false, Kind::automatic);
      require(!f.error && f.suggested == k, "automatic slot classification");
      require(near(f.results[0].p[0], 3) && near(f.results[0].p[1], 6) &&
                  near(f.results[0].p[3], 7) && near(f.results[0].p[4], 2) &&
                  f.results[0].rms < 1e-6,
              "rotated slot dimensions and center");
    }
    for (unsigned i = 0; i < 20; ++i)
      p[i] = {4, static_cast<double>(i) - 8, 0};
    auto line = run({p.data(), 20}, false, Kind::automatic);
    require(!line.error && line.suggested == Kind::line2 &&
                line.results[0].rms < 1e-6,
            "vertical line (not y=f(x))");
    require(run({p.data(), 20}, false, Kind::circle).error != nullptr,
            "collinear circle rejected");
    for (unsigned i = 0; i < 20; ++i)
      p[i] = turn({0, 0, static_cast<double>(i) - 8});
    auto line3 = run({p.data(), 20}, true, Kind::automatic);
    require(!line3.error && line3.suggested == Kind::line3 &&
                line3.results[0].rms < 1e-5,
            "3D line");
    unsigned n = 0;
    for (int x = -2; x <= 2; ++x)
      for (int y = -2; y <= 2; ++y)
        p[n++] = turn({static_cast<double>(x), static_cast<double>(y), 0});
    auto plane = run({p.data(), n}, true, Kind::automatic);
    require(!plane.error && plane.suggested == Kind::plane &&
                plane.results[0].rms < 1e-6,
            "rotated plane");
    require(near(plane.results[0].p[0], 12) &&
                near(plane.results[0].p[1], -8) &&
                near(plane.results[0].p[2], 5),
            "plane centroid reference");
    n = 0;
    for (unsigned j = 1; j < 6; ++j)
      for (unsigned i = 0; i < 12; ++i) {
        double t = 2 * pi * i / 12, a = pi * j / 6;
        p[n++] = turn({4 * std::sin(a) * std::cos(t),
                       4 * std::sin(a) * std::sin(t), 4 * std::cos(a)});
      }
    auto sphere = run({p.data(), n}, true, Kind::automatic);
    require(!sphere.error && sphere.suggested == Kind::sphere, "auto sphere");
    require(near(sphere.results[0].p[3], 4) &&
                near(sphere.results[0].p[0], 12) &&
                sphere.results[0].rms < 1e-6,
            "sphere geometry");
    n = 0;
    for (int j = -2; j <= 2; ++j)
      for (unsigned i = 0; i < 16; ++i) {
        double t = 2 * pi * i / 16;
        p[n++] = turn(
            {2 * std::cos(t), 2 * std::sin(t), static_cast<double>(j) * 3});
      }
    auto cylinder = run({p.data(), n}, true, Kind::automatic);
    require(!cylinder.error && cylinder.suggested == Kind::cylinder,
            "auto cylinder");
    require(near(cylinder.results[0].p[3], 2) &&
                near(cylinder.results[0].span, 12) &&
                cylinder.results[0].rms < 1e-5,
            "cylinder axis/radius/span");
    for (unsigned i = 0; i < 32; ++i) {
      double t = 2 * pi * i / 32, r = 5 + .04 * std::cos(3 * t);
      p[i] = {r * std::cos(t), r * std::sin(t), 0};
    }
    auto noisy = run({p.data(), 32}, false, Kind::circle);
    require(!noisy.error && near(noisy.results[0].p[3], 5, 1e-4) &&
                near(noisy.results[0].form, .08, 1e-4),
            "sampled form residual range");
    p[0].x += 1;
    auto outlier = run({p.data(), 32}, false, Kind::circle);
    require(!outlier.error, "outlier fits");
    double ls_absolute = 0, l1_absolute = 0;
    for (unsigned i = 0; i < 32; ++i) {
      ls_absolute +=
          std::abs(residual(Kind::circle, outlier.results[0].p, p[i]));
      l1_absolute +=
          std::abs(residual(Kind::circle, outlier.results[1].p, p[i]));
    }
    require(l1_absolute <= ls_absolute + 1e-6, "absolute solution");
    require(outlier.results[2].maximum <= outlier.results[0].maximum + 1e-6,
            "minimax worst-error improvement");
    Engine engine;
    Context cancelled{[](void *) { return false; }, nullptr};
    auto stopped =
        engine.run({p.data(), 32}, false, Kind::automatic, cancelled);
    require(stopped.cancelled, "cooperative cancellation");
    p.fill({1, 1, 1});
    require(run(p, true, Kind::sphere).error != nullptr,
            "coincident rejection");
    Document d;
    d.name[0] = 'A';
    d.count = 3;
    d.points[0] = {1.25, -2, 0};
    d.points[1] = {3, 4, 0};
    d.points[2] = {5, 6, 0};
    std::array<std::uint8_t, encoded_capacity> bytes{};
    const auto size = encode(d, bytes);
    Document back;
    require(decode({bytes.data(), size}, back) && back.count == 3 &&
                back.name[0] == 'A' && back.points[0].x == 1.25,
            "explicit endian document roundtrip");
    require(!decode({bytes.data(), size - 1}, back),
            "truncated document rejected");
    bytes[0] = 2;
    require(!decode({bytes.data(), size}, back), "invalid mode rejected");
    double value{};
    require(number("-1.25e2", value) && value == -125 &&
                !number("nan", value) && !number("1e", value) &&
                !number("0x10", value),
            "strict numeric input");
    Text<> t;
    t.number(-123.5);
    require(t.view() == "-123.5", "number display");
    std::cout << "Feature fits: nine geometries, three objectives, transforms, "
                 "degeneracy, cancellation and codec PASS\n";
  } catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
  }
}

#pragma once
#include "math.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string_view>

namespace feature {
constexpr double pi = 3.14159265358979323846;
constexpr std::size_t max_points = 256;
struct Vec {
  double x{}, y{}, z{};
};
inline Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec operator*(Vec a, double b) { return {a.x * b, a.y * b, a.z * b}; }
inline double dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline double norm(Vec a) { return math::sqrt(dot(a, a)); }
inline Vec cross(Vec a, Vec b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline Vec unit(Vec a) {
  const auto n = norm(a);
  return n > 0 ? a * (1 / n) : Vec{1, 0, 0};
}
enum class Kind {
  automatic,
  line2,
  circle,
  round_slot,
  flat_slot,
  ellipse,
  line3,
  plane,
  sphere,
  cylinder
};
enum class Method { least_squares, absolute, minimax };
constexpr std::array<std::string_view, 10> names{
    "Auto",    "Line",    "Circle", "Round slot", "Flat slot",
    "Ellipse", "3D line", "Plane",  "Sphere",     "Cylinder"};
constexpr std::array<std::string_view, 3> methods{
    "Least squares", "Least absolute", "Minimax (local)"};
inline bool is3(Kind k) { return k >= Kind::line3; }
inline unsigned minimum(Kind k) {
  return k == Kind::line2 || k == Kind::line3    ? 2U
         : k == Kind::circle || k == Kind::plane ? 3U
         : k == Kind::sphere                     ? 4U
                                                 : 6U;
}
using Params = std::array<double, 7>; // center XYZ, radius/half-length,
                                      // half-width, azimuth, elevation
struct Result {
  Kind kind{};
  Method method{};
  Params p{};
  bool valid{}, converged{};
  double rms{}, form{}, maximum{}, objective{}, span{};
};
using Yield = bool (*)(void *);
struct Context {
  Yield yield{};
  void *user{};
  unsigned calls{};
  bool cancelled{};
  bool poll() {
    if ((++calls % 8U) == 0 && yield && !yield(user))
      cancelled = true;
    return !cancelled;
  }
};
inline Vec center(const Params &p) { return {p[0], p[1], p[2]}; }
inline Vec direction(const Params &p) {
  return {math::cos(p[5]) * math::cos(p[6]), math::sin(p[5]) * math::cos(p[6]),
          math::sin(p[6])};
}
inline void orient(Params &p, Vec d) {
  d = unit(d);
  p[5] = math::atan2(d.y, d.x);
  p[6] = math::asin(std::clamp(d.z, -1., 1.));
}

// True shortest distance to an ellipse, including interior/axis points.
inline double ellipse_distance(double x, double y, double a, double b) {
  x = math::abs(x);
  y = math::abs(y);
  if (a < b) {
    std::swap(a, b);
    std::swap(x, y);
  }
  double ex{}, ey{};
  if (y < 1e-15) {
    const double gap = a * a - b * b;
    if (gap > 0 && a * x < gap) {
      ex = a * a * x / gap;
      ey = b * math::sqrt(std::max(0., 1 - ex * ex / (a * a)));
    } else {
      ex = a;
      ey = 0;
    }
  } else {
    double lo = -b * b, hi = std::max(0., math::hypot(a * x, b * y));
    for (unsigned i = 0; i < 52; ++i) {
      const double t = (lo + hi) * .5;
      const double u = a * x / (t + a * a), v = b * y / (t + b * b);
      if (u * u + v * v > 1)
        lo = t;
      else
        hi = t;
    }
    const double t = (lo + hi) * .5;
    ex = a * a * x / (t + a * a);
    ey = b * b * y / (t + b * b);
  }
  const double d = math::hypot(x - ex, y - ey);
  return x * x / (a * a) + y * y / (b * b) < 1 ? -d : d;
}
inline double residual(Kind k, const Params &p, Vec point) {
  const Vec v = point - center(p), d = direction(p);
  if (k == Kind::sphere)
    return norm(v) - p[3];
  if (k == Kind::plane)
    return dot(v, d);
  if (k == Kind::line3 || k == Kind::cylinder) {
    const double r = norm(v - d * dot(v, d));
    return k == Kind::cylinder ? r - p[3] : r;
  }
  const double x = v.x * math::cos(p[5]) + v.y * math::sin(p[5]);
  const double y = -v.x * math::sin(p[5]) + v.y * math::cos(p[5]);
  if (k == Kind::line2)
    return y;
  if (k == Kind::circle)
    return math::hypot(x, y) - p[3];
  if (k == Kind::ellipse)
    return ellipse_distance(x, y, p[3], p[4]);
  if (k == Kind::round_slot)
    return math::hypot(std::max(math::abs(x) - (p[3] - p[4]), 0.), y) - p[4];
  const double dx = math::abs(x) - p[3], dy = math::abs(y) - p[4];
  return math::hypot(std::max(dx, 0.), std::max(dy, 0.)) +
         std::min(std::max(dx, dy), 0.);
}
inline bool allowed(Kind k, const Params &p) {
  for (double n : p)
    if (!math::isfinite(n) || math::abs(n) > 1000)
      return false;
  if (k == Kind::line2 || k == Kind::line3 || k == Kind::plane)
    return true;
  if (p[3] < 1e-7 || p[3] > 100)
    return false;
  if (k == Kind::ellipse || k == Kind::round_slot || k == Kind::flat_slot)
    return p[4] >= 1e-7 && p[4] <= 100 &&
           (k != Kind::round_slot || p[3] >= p[4]);
  return true;
}
inline double cost(Kind k, Method m, const Params &p,
                   std::span<const Vec> points, Context &c) {
  if (!c.poll() || !allowed(k, p))
    return 1e100;
  double sum{};
  for (auto v : points) {
    const double r = math::abs(residual(k, p, v));
    if (m == Method::minimax)
      sum = std::max(sum, r);
    else
      sum += m == Method::least_squares ? r * r : r;
  }
  return m == Method::minimax ? sum : sum / static_cast<double>(points.size());
}
struct Axes {
  std::array<Vec, 3> v{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
  std::array<double, 3> value{};
};
inline Axes principal(std::span<const Vec> points) {
  double a[3][3]{}, v[3][3]{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
  for (auto p : points) {
    const double q[]{p.x, p.y, p.z};
    for (unsigned i = 0; i < 3; ++i)
      for (unsigned j = 0; j < 3; ++j)
        a[i][j] += q[i] * q[j];
  }
  for (unsigned iter = 0; iter < 40; ++iter) {
    unsigned p = 0, q = 1;
    for (unsigned i = 0; i < 3; ++i)
      for (unsigned j = i + 1; j < 3; ++j)
        if (math::abs(a[i][j]) > math::abs(a[p][q])) {
          p = i;
          q = j;
        }
    if (math::abs(a[p][q]) < 1e-14)
      break;
    const double angle = .5 * math::atan2(2 * a[p][q], a[q][q] - a[p][p]),
                 c = math::cos(angle), s = math::sin(angle);
    const double app = a[p][p], aqq = a[q][q], apq = a[p][q];
    for (unsigned j = 0; j < 3; ++j)
      if (j != p && j != q) {
        const double ap = a[j][p], aq = a[j][q];
        a[j][p] = a[p][j] = c * ap - s * aq;
        a[j][q] = a[q][j] = s * ap + c * aq;
      }
    a[p][p] = c * c * app - 2 * c * s * apq + s * s * aqq;
    a[q][q] = s * s * app + 2 * c * s * apq + c * c * aqq;
    a[p][q] = a[q][p] = 0;
    for (unsigned j = 0; j < 3; ++j) {
      const double vp = v[j][p], vq = v[j][q];
      v[j][p] = c * vp - s * vq;
      v[j][q] = s * vp + c * vq;
    }
  }
  Axes out;
  for (unsigned i = 0; i < 3; ++i) {
    out.value[i] = a[i][i];
    out.v[i] = {v[0][i], v[1][i], v[2][i]};
  }
  for (unsigned i = 0; i < 3; ++i)
    for (unsigned j = i + 1; j < 3; ++j)
      if (out.value[j] > out.value[i]) {
        std::swap(out.value[i], out.value[j]);
        std::swap(out.v[i], out.v[j]);
      }
  return out;
}
inline bool solve(double a[7][8], unsigned n, double *out) {
  for (unsigned i = 0; i < n; ++i) {
    unsigned pivot = i;
    for (unsigned j = i + 1; j < n; ++j)
      if (math::abs(a[j][i]) > math::abs(a[pivot][i]))
        pivot = j;
    if (math::abs(a[pivot][i]) < 1e-14)
      return false;
    for (unsigned j = i; j <= n; ++j)
      std::swap(a[i][j], a[pivot][j]);
    const double d = a[i][i];
    for (unsigned j = i; j <= n; ++j)
      a[i][j] /= d;
    for (unsigned r = 0; r < n; ++r)
      if (r != i) {
        const double f = a[r][i];
        for (unsigned j = i; j <= n; ++j)
          a[r][j] -= f * a[i][j];
      }
  }
  for (unsigned i = 0; i < n; ++i)
    out[i] = a[i][n];
  return true;
}
inline Params seed(Kind k, std::span<const Vec> points, const Axes &axes,
                   unsigned variant) {
  Params p{};
  orient(p, axes.v[variant % 3]);
  if (k == Kind::plane)
    orient(p, axes.v[2]);
  if (!is3(k)) {
    p[5] = math::atan2(axes.v[0].y, axes.v[0].x) + (variant % 4) * pi / 4;
    p[6] = 0;
  }
  if (k == Kind::sphere || k == Kind::circle) {
    const unsigned n = k == Kind::sphere ? 4U : 3U;
    double a[7][8]{};
    for (auto v : points) {
      const double row[]{2 * v.x, 2 * v.y, n == 4 ? 2 * v.z : 1., 1.},
          rhs = dot(v, v);
      for (unsigned i = 0; i < n; ++i) {
        for (unsigned j = 0; j < n; ++j)
          a[i][j] += row[i] * row[j];
        a[i][n] += row[i] * rhs;
      }
    }
    double x[7]{};
    if (solve(a, n, x)) {
      p[0] = x[0];
      p[1] = x[1];
      p[2] = n == 4 ? x[2] : 0;
    }
    for (auto v : points)
      p[3] += norm(v - center(p)) / static_cast<double>(points.size());
  } else if (k == Kind::cylinder) {
    for (auto v : points)
      p[3] += norm(v - direction(p) * dot(v, direction(p))) /
              static_cast<double>(points.size());
  } else if (k == Kind::ellipse || k == Kind::round_slot ||
             k == Kind::flat_slot) {
    double xmin = 1e9, xmax = -1e9, ymin = 1e9, ymax = -1e9;
    const double c = math::cos(p[5]), s = math::sin(p[5]);
    for (auto v : points) {
      double x = v.x * c + v.y * s, y = -v.x * s + v.y * c;
      xmin = std::min(xmin, x);
      xmax = std::max(xmax, x);
      ymin = std::min(ymin, y);
      ymax = std::max(ymax, y);
    }
    p[0] = (xmin + xmax) * .5 * c - (ymin + ymax) * .5 * s;
    p[1] = (xmin + xmax) * .5 * s + (ymin + ymax) * .5 * c;
    p[3] = std::max((xmax - xmin) * .5, 1e-5);
    p[4] = std::max((ymax - ymin) * .5, 1e-5);
    if (p[3] < p[4]) {
      std::swap(p[3], p[4]);
      p[5] += pi / 2;
    }
  }
  return p;
}
inline unsigned parameters(Kind k, std::array<unsigned, 7> &ix) {
  unsigned n = 0;
  ix[n++] = 0;
  ix[n++] = 1;
  if (is3(k))
    ix[n++] = 2;
  if (k == Kind::sphere || k == Kind::circle || k == Kind::cylinder ||
      k == Kind::ellipse || k == Kind::round_slot || k == Kind::flat_slot)
    ix[n++] = 3;
  if (k == Kind::ellipse || k == Kind::round_slot || k == Kind::flat_slot)
    ix[n++] = 4;
  if (k != Kind::circle && k != Kind::sphere)
    ix[n++] = 5;
  if (is3(k) && k != Kind::sphere)
    ix[n++] = 6;
  return n;
}
// Damped Gauss-Newton on geometric residuals, normalized before entry.
inline Params least_squares(Kind k, Params p, std::span<const Vec> points,
                            Context &ctx, bool &converged) {
  std::array<unsigned, 7> ix{};
  const unsigned n = parameters(k, ix);
  double lambda = 1e-4;
  double best = cost(k, Method::least_squares, p, points, ctx);
  converged = best < 1e-24;
  for (unsigned iter = 0; iter < 90 && !ctx.cancelled && !converged; ++iter) {
    double a[7][8]{};
    for (auto v : points) {
      if (!ctx.poll())
        return p;
      const double r = residual(k, p, v);
      double jac[7]{};
      for (unsigned j = 0; j < n; ++j) {
        auto q = p;
        const double h = 1e-5;
        q[ix[j]] += h;
        const double high = residual(k, q, v);
        q[ix[j]] -= 2 * h;
        jac[j] = (high - residual(k, q, v)) / (2 * h);
      }
      for (unsigned i = 0; i < n; ++i) {
        for (unsigned j = 0; j < n; ++j)
          a[i][j] += jac[i] * jac[j];
        a[i][n] -= jac[i] * r;
      }
    }
    for (unsigned i = 0; i < n; ++i)
      a[i][i] += lambda;
    double step[7]{};
    if (!solve(a, n, step))
      break;
    auto q = p;
    double change{};
    for (unsigned i = 0; i < n; ++i) {
      q[ix[i]] += step[i];
      change += step[i] * step[i];
    }
    const double next = cost(k, Method::least_squares, q, points, ctx);
    if (next <= best) {
      converged = change < 1e-16 || next < 1e-24;
      p = q;
      best = next;
      lambda = std::max(1e-10, lambda * .3);
    } else {
      lambda *= 10;
      if (lambda > 1e12)
        break;
    }
  }
  return p;
}
// Bounded Nelder-Mead for nonsmooth L1/L-infinity objectives. Results are
// local, never advertised as certified global minimum-zone/envelope solutions.
inline Params alternative(Kind k, Method method, Params p,
                          std::span<const Vec> points, Context &ctx,
                          bool &converged) {
  std::array<unsigned, 7> ix{};
  const unsigned n = parameters(k, ix);
  std::array<Params, 8> simplex{};
  std::array<double, 8> score{};
  for (unsigned i = 0; i <= n; ++i) {
    simplex[i] = p;
    if (i)
      simplex[i][ix[i - 1]] += .015;
    score[i] = cost(k, method, simplex[i], points, ctx);
  }
  converged = false;
  for (unsigned iter = 0; iter < 900 && !ctx.cancelled; ++iter) {
    for (unsigned i = 0; i <= n; ++i)
      for (unsigned j = i + 1; j <= n; ++j)
        if (score[j] < score[i]) {
          std::swap(score[i], score[j]);
          std::swap(simplex[i], simplex[j]);
        }
    double spread{};
    for (unsigned i = 1; i <= n; ++i)
      for (unsigned j = 0; j < n; ++j)
        spread =
            std::max(spread, math::abs(simplex[i][ix[j]] - simplex[0][ix[j]]));
    if (spread < 1e-7) {
      converged = true;
      break;
    }
    Params mean = p;
    for (unsigned j = 0; j < n; ++j) {
      mean[ix[j]] = 0;
      for (unsigned i = 0; i < n; ++i)
        mean[ix[j]] += simplex[i][ix[j]] / n;
    }
    auto trial = [&](double factor) {
      auto q = mean;
      for (unsigned j = 0; j < n; ++j)
        q[ix[j]] += factor * (mean[ix[j]] - simplex[n][ix[j]]);
      return q;
    };
    auto r = trial(1);
    const double sr = cost(k, method, r, points, ctx);
    if (sr < score[0]) {
      auto e = trial(2);
      const double se = cost(k, method, e, points, ctx);
      simplex[n] = se < sr ? e : r;
      score[n] = std::min(se, sr);
    } else if (sr < score[n - 1]) {
      simplex[n] = r;
      score[n] = sr;
    } else {
      const bool outside = sr < score[n];
      auto c = trial(outside ? .5 : -.5);
      const double sc = cost(k, method, c, points, ctx);
      if (sc < (outside ? sr : score[n])) {
        simplex[n] = c;
        score[n] = sc;
      } else
        for (unsigned i = 1; i <= n; ++i) {
          for (unsigned j = 0; j < n; ++j)
            simplex[i][ix[j]] = (simplex[0][ix[j]] + simplex[i][ix[j]]) * .5;
          score[i] = cost(k, method, simplex[i], points, ctx);
        }
    }
  }
  unsigned best = 0;
  for (unsigned i = 1; i <= n; ++i)
    if (score[i] < score[best])
      best = i;
  return simplex[best];
}
struct Fits {
  std::array<Result, 3> results{};
  Kind suggested{};
  bool ambiguous{}, cancelled{};
  const char *error{};
};
class Engine {
  std::array<Vec, max_points> normalized_{};

public:
  Fits run(std::span<const Vec> input, bool three, Kind requested,
           Context &ctx) {
    Fits out;
    if (input.size() > max_points || input.size() < 2) {
      out.error = "Need 2 to 256 points";
      return out;
    }
    Vec origin{};
    for (auto v : input) {
      if (!math::isfinite(v.x) || !math::isfinite(v.y) ||
          !math::isfinite(v.z)) {
        out.error = "Non-finite coordinate";
        return out;
      }
      origin = origin + v * (1. / static_cast<double>(input.size()));
    }
    if (!three)
      origin.z = 0;
    double scale{};
    for (std::size_t i = 0; i < input.size(); ++i) {
      auto v = input[i];
      if (!three)
        v.z = 0;
      normalized_[i] = v - origin;
      scale = std::max(scale, norm(normalized_[i]));
    }
    if (scale < 1e-12) {
      out.error = "Coincident points; no fit";
      return out;
    }
    for (std::size_t i = 0; i < input.size(); ++i)
      normalized_[i] = normalized_[i] * (1 / scale);
    const std::span<const Vec> points{normalized_.data(), input.size()};
    const auto axes = principal(points);
    std::array<Result, 10> candidates{};
    double best_score = 1e100, second = 1e100;
    for (unsigned kind = 1; kind < 10 && !ctx.cancelled; ++kind) {
      const auto k = static_cast<Kind>(kind);
      if (is3(k) != three || input.size() < minimum(k))
        continue;
      // Rank checks prevent a circle/plane/sphere being inferred from a line,
      // and a sphere/cylinder being inferred from a single planar ring.
      if (k != Kind::line2 && k != Kind::line3 &&
          axes.value[1] < axes.value[0] * 1e-10)
        continue;
      if ((k == Kind::sphere || k == Kind::cylinder) &&
          axes.value[2] < axes.value[0] * 1e-10)
        continue;
      Result r;
      r.kind = k;
      double score = 1e100;
      const unsigned starts =
          k == Kind::cylinder ? 3U
          : k == Kind::round_slot || k == Kind::flat_slot || k == Kind::ellipse
              ? 4U
              : 1U;
      for (unsigned s = 0; s < starts && !ctx.cancelled; ++s) {
        bool converged{};
        auto p =
            least_squares(k, seed(k, points, axes, s), points, ctx, converged);
        const double v = cost(k, Method::least_squares, p, points, ctx);
        if (v < score) {
          score = v;
          r.p = p;
          r.converged = converged;
        }
      }
      r.valid = score < 1e90 && allowed(k, r.p);
      r.objective = score;
      candidates[kind] = r;
      // A small complexity penalty prevents five-parameter shapes winning
      // against an equally plausible circle/line solely by overfitting.
      std::array<unsigned, 7> ix{};
      const double ranked = math::log(std::max(score, 1e-12)) +
                            static_cast<double>(parameters(k, ix)) *
                                math::log(static_cast<double>(points.size())) /
                                static_cast<double>(points.size());
      if (r.valid && ranked < best_score) {
        second = best_score;
        best_score = ranked;
        out.suggested = k;
      } else if (r.valid)
        second = std::min(second, ranked);
    }
    out.ambiguous = second - best_score < .5;
    const auto chosen =
        requested == Kind::automatic ? out.suggested : requested;
    if (chosen == Kind::automatic ||
        !candidates[static_cast<unsigned>(chosen)].valid) {
      out.error = "Insufficient spread/points for type";
      out.cancelled = ctx.cancelled;
      return out;
    }
    out.results[0] = candidates[static_cast<unsigned>(chosen)];
    for (unsigned m = 1; m < 3 && !ctx.cancelled; ++m) {
      auto &r = out.results[m];
      r = out.results[0];
      r.method = static_cast<Method>(m);
      r.p = alternative(chosen, r.method, r.p, points, ctx, r.converged);
      r.objective = cost(chosen, r.method, r.p, points, ctx);
    }
    for (auto &r : out.results) {
      // Canonical reference: project centroid onto an infinite line/plane;
      // cylinder center is the fitted axis point at sampled axial midspan.
      if (chosen == Kind::plane) {
        auto c = center(r.p), d = direction(r.p);
        c = d * dot(c, d);
        r.p[0] = c.x;
        r.p[1] = c.y;
        r.p[2] = c.z;
      }
      if (chosen == Kind::line2 || chosen == Kind::line3 ||
          chosen == Kind::cylinder) {
        auto d = direction(r.p), c = center(r.p);
        double lo = 1e9, hi = -1e9;
        for (auto v : points) {
          double t = dot(v - c, d);
          lo = std::min(lo, t);
          hi = std::max(hi, t);
        }
        r.span = (hi - lo) * scale;
        c = c + d * ((lo + hi) * .5);
        r.p[0] = c.x;
        r.p[1] = c.y;
        r.p[2] = c.z;
      }
      double lo = 1e100, hi = -1e100;
      for (auto v : points) {
        double e = residual(chosen, r.p, v) * scale;
        lo = std::min(lo, e);
        hi = std::max(hi, e);
        r.rms += e * e;
        r.maximum = std::max(r.maximum, math::abs(e));
      }
      r.rms = math::sqrt(r.rms / static_cast<double>(points.size()));
      r.form = chosen == Kind::line3 ? 2 * hi : hi - lo;
      for (unsigned j = 0; j < 5; ++j)
        r.p[j] *= scale;
      r.p[0] += origin.x;
      r.p[1] += origin.y;
      r.p[2] += origin.z;
      if ((chosen == Kind::ellipse || chosen == Kind::flat_slot) &&
          r.p[3] < r.p[4]) {
        std::swap(r.p[3], r.p[4]);
        r.p[5] += pi / 2;
      }
    }
    out.cancelled = ctx.cancelled;
    return out;
  }
};
} // namespace feature

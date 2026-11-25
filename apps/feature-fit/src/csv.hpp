#pragma once
#include "document.hpp"
#include "text.hpp"

namespace feature::csv {
constexpr unsigned max_columns = 32, field_capacity = 128;
struct Row {
  std::array<std::array<char, field_capacity>, max_columns> fields{};
  unsigned count{}, record{};
  std::string_view field(unsigned i) const { return fields[i].data(); }
};
inline std::string_view trim(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t'))
    s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t'))
    s.remove_suffix(1);
  return s;
}
// Streaming RFC-style comma CSV. Blank physical records are ignored. Quoted
// commas/newlines and doubled quotes are preserved; numbers use decimal dots.
template <class Get> struct Reader {
  Get get;
  unsigned records{};
  int pending{-3};
  bool first{true};
  const char *error{};
  int take() {
    if (pending != -3) {
      int c = pending;
      pending = -3;
      return c;
    }
    return get();
  }
  bool next(Row &row) {
    for (;;) {
      row = {};
      unsigned col = 0, n = 0;
      bool quoted = false, closed = false, touched = false;
      auto put = [&](int c) {
        if (n + 1 >= field_capacity) {
          error = "Field exceeds 127 bytes";
          return false;
        }
        row.fields[col][n++] = static_cast<char>(c);
        return true;
      };
      for (;;) {
        int c = take();
        if (first) {
          first = false;
          if (c == 0xef) {
            if (take() != 0xbb || take() != 0xbf) {
              error = "Invalid UTF-8 BOM";
              return false;
            }
            c = take();
          }
        }
        if (c == -2) {
          error = "CSV read failed";
          return false;
        }
        if (c == 0) {
          error = "NUL in CSV; use UTF-8 text";
          return false;
        }
        if (quoted) {
          if (c < 0) {
            error = "Unclosed quoted field";
            return false;
          }
          if (c == '"') {
            quoted = false;
            closed = true;
          } else if (!put(c))
            return false;
          continue;
        }
        if (closed && c == '"') {
          quoted = true;
          closed = false;
          if (!put(c))
            return false;
          continue;
        }
        if (c == ',' || c == '\n' || c == '\r' || c < 0) {
          row.count = col + 1;
          if (c == ',') {
            touched = true;
            if (++col == max_columns) {
              error = "More than 32 CSV columns";
              return false;
            }
            n = 0;
            closed = false;
            continue;
          }
          if (c == '\r') {
            int d = take();
            if (d != '\n')
              pending = d;
          }
          if (c < 0 && !touched && n == 0 && col == 0)
            return false;
          ++records;
          row.record = records;
          if (!touched && col == 0 && trim(row.field(0)).empty())
            break;
          return true;
        }
        touched = true;
        if (closed) {
          if (c == ' ' || c == '\t')
            continue;
          error = "Text after closing quote";
          return false;
        }
        if (c == '"') {
          if (n != 0) {
            error = "Quote inside unquoted field";
            return false;
          }
          quoted = true;
          continue;
        }
        if (!put(c))
          return false;
      }
    }
  }
};
struct Mapping {
  unsigned x{}, y{1}, z{2};
  bool three{}, header{};
};
struct Info {
  unsigned columns{}, rows{};
  Mapping mapping;
  std::array<Text<40>, max_columns> labels{};
};
template <class Get> bool inspect(Get get, Info &info, Text<96> &message) {
  info = {};
  Reader<Get> reader{get};
  Row row;
  while (reader.next(row)) {
    if (!info.rows) {
      info.columns = row.count;
      if (row.count < 2) {
        message.add("CSV needs at least two columns");
        return false;
      }
      unsigned numeric = 0;
      for (unsigned i = 0; i < row.count; ++i) {
        double n;
        numeric += number(trim(row.field(i)), n) ? 1U : 0U;
      }
      info.mapping.header = numeric == 0;
      info.mapping.three = row.count == 3 || row.count > 3;
      for (unsigned i = 0; i < row.count; ++i) {
        info.labels[i].integer(i + 1);
        info.labels[i].add(": ");
        for (char c : trim(row.field(i)).substr(0, 26))
          info.labels[i].add(c >= 32 && c <= 126 ? std::string_view(&c, 1)
                                                 : "?");
      }
    } else if (row.count != info.columns) {
      message.add("Row ");
      message.integer(row.record);
      message.add(": column count differs");
      return false;
    }
    ++info.rows;
    if (info.rows > max_points + 1) {
      message.add("CSV exceeds 256 points plus header");
      return false;
    }
  }
  if (reader.error) {
    message.add(reader.error);
    return false;
  }
  if (!info.rows) {
    message.add("CSV is empty");
    return false;
  }
  return true;
}
template <class Get>
bool load(Get get, const Info &info, Mapping m, Document &stage,
          Text<96> &message) {
  if (m.x >= info.columns || m.y >= info.columns ||
      (m.three && m.z >= info.columns) || m.x == m.y ||
      (m.three && (m.x == m.z || m.y == m.z))) {
    message.add("Choose distinct X, Y and optional Z");
    return false;
  }
  Reader<Get> reader{get};
  Row row;
  unsigned rows = 0;
  stage.count = 0;
  while (reader.next(row)) {
    if (m.header && rows++ == 0)
      continue;
    if (row.count != info.columns) {
      message.add("CSV columns changed");
      return false;
    }
    if (stage.count == max_points) {
      message.add("CSV exceeds 256 points");
      return false;
    }
    Vec p{};
    if (!number(trim(row.field(m.x)), p.x) ||
        !number(trim(row.field(m.y)), p.y) ||
        (m.three && !number(trim(row.field(m.z)), p.z))) {
      message.add("Row ");
      message.integer(row.record);
      message.add(": invalid coordinate");
      return false;
    }
    stage.points[stage.count++] = p;
  }
  if (reader.error) {
    message.add(reader.error);
    return false;
  }
  if (!stage.count) {
    message.add("CSV has no point rows");
    return false;
  }
  stage.three = m.three;
  stage.requested = Kind::automatic;
  return true;
}
} // namespace feature::csv

#pragma once
#include "csv.hpp"
#include <calc/cpp.hpp>
#include <calc/ui.hpp>

namespace feature {
// Staging is separate from the active document; errors/cancel never publish a
// partly read feature. No raw CSV is kept in RAM.
inline Document import_stage;
struct CsvFile {
  const CalcApi *api;
  CalcFileHandle handle{};
  std::array<unsigned char, 512> buffer{};
  std::size_t pos{}, size{}, total{};
  bool exit{}, cancelled{};
  explicit CsvFile(const CalcApi *a) : api(a) {}
  ~CsvFile() { close(); }
  void close() {
    if (handle) {
      (void)api->files->close(api->files->context, handle);
      handle = 0;
    }
  }
  bool open(std::string_view path) {
    close();
    pos = size = total = 0;
    return api->files->open(api->files->context, path.data(), path.size(),
                            CALC_FILE_OPEN_READ, &handle) == CALC_OK;
  }
  int get() {
    if (pos == size) {
      CalcInputEvent e{};
      e.struct_size = sizeof(e);
      auto r = api->input->poll_event(api->input->context, &e);
      if (r == CALC_ERROR_EXIT_REQUESTED) {
        exit = true;
        return -2;
      }
      if (r == CALC_OK && e.type == CALC_INPUT_EVENT_KEY_DOWN &&
          e.key == CALC_KEY_BACK) {
        cancelled = true;
        return -2;
      }
      if (r != CALC_OK && r != CALC_ERROR_WOULD_BLOCK)
        return -2;
      r = api->files->read(api->files->context, handle, buffer.data(),
                           buffer.size(), &size);
      pos = 0;
      if (r != CALC_OK)
        return -2;
      if (!size)
        return -1;
      total += size;
      if (total > 256 * 1024)
        return -2;
    }
    return buffer[pos++];
  }
};
// Return OK only when the complete, mapped feature is in import_stage.
inline CalcResult import_csv(const CalcApi *api, const calc::ui::Style &style,
                             CalcColor background, Text<96> &message) {
  using namespace calc::ui;
  calc::sdk::Canvas canvas(api->display);
  calc::sdk::NetworkImport service(api);
  if (!service.valid()) {
    message.add("File import service unavailable");
    return CALC_ERROR_UNSUPPORTED;
  }
  auto r = api->files->make_directory(api->files->context, "csv", 3);
  if (r == CALC_ERROR_ALREADY_EXISTS) {
    CalcFileInfo info{};
    info.struct_size = sizeof(info);
    r = api->files->stat(api->files->context, "csv", 3, &info);
    if (r == CALC_OK && (info.flags & CALC_FILE_INFO_DIRECTORY) == 0)
      r = CALC_ERROR_INVALID_ARGUMENT;
  }
  if (r != CALC_OK) {
    message.add("Cannot prepare CSV storage");
    message.add(" (");
    message.integer(r);
    message.add(")");
    return r;
  }
  CalcNetworkImportHandle job{};
  r = service.request("csv", job);
  if (r != CALC_OK) {
    message.add(r == CALC_ERROR_EXIT_REQUESTED ? "Import cancelled"
                                               : "Cannot open file picker");
    return r == CALC_ERROR_EXIT_REQUESTED
               ? static_cast<CalcResult>(CALC_ERROR_WOULD_BLOCK)
               : r;
  }
  Label heading(100, {8, 8, 304, 22}, "IMPORT CSV", style);
  Label progress(101, {8, 48, 304, 24}, "Reading file... Esc cancels", style);
  Form<2> transfer;
  transfer.add(heading);
  transfer.add(progress);
  (void)canvas.clear(background);
  (void)transfer.draw(canvas);
  (void)canvas.present();
  CalcNetworkImportStatus state{};
  bool exit = false, cancelled = false;
  Text<96> progress_text;
  std::uint64_t last_bytes = ~std::uint64_t{0}, last_total = ~std::uint64_t{0};
  for (;;) {
    CalcInputEvent e{};
    e.struct_size = sizeof(e);
    const auto input = api->input->poll_event(api->input->context, &e);
    if (!cancelled &&
        (input == CALC_ERROR_EXIT_REQUESTED ||
         (input == CALC_OK && e.type == CALC_INPUT_EVENT_KEY_DOWN &&
          e.key == CALC_KEY_BACK))) {
      exit = input == CALC_ERROR_EXIT_REQUESTED;
      cancelled = true;
      (void)service.cancel(job);
    }
    r = service.status(job, state);
    if (r != CALC_OK || state.state == CALC_NETWORK_IMPORT_COMPLETED ||
        state.state == CALC_NETWORK_IMPORT_FAILED ||
        state.state == CALC_NETWORK_IMPORT_CANCELLED)
      break;
    if (state.bytes_transferred != last_bytes ||
        state.bytes_total != last_total) {
      last_bytes = state.bytes_transferred;
      last_total = state.bytes_total;
      progress_text = {};
      progress_text.add("CSV bytes ");
      progress_text.integer(last_bytes);
      progress_text.add(" / ");
      progress_text.integer(last_total);
      progress.set_text(progress_text.view());
      (void)transfer.draw_updates(canvas, background);
      (void)canvas.present();
    }
    api->core->sleep_milliseconds(api->core->context, 10);
  }
  (void)service.release(job);
  if (state.state == CALC_NETWORK_IMPORT_COMPLETED && (exit || cancelled) &&
      state.local_path_length < sizeof(state.local_path)) {
    const std::string_view done(state.local_path, state.local_path_length);
    if (done.starts_with("csv/"))
      (void)api->files->remove(api->files->context, done.data(), done.size());
  }
  if (exit)
    return CALC_ERROR_EXIT_REQUESTED;
  if (cancelled || r != CALC_OK ||
      state.state != CALC_NETWORK_IMPORT_COMPLETED || state.result != CALC_OK) {
    message.add(cancelled ? "Import cancelled"
                          : "File transfer failed; points retained");
    return CALC_ERROR_WOULD_BLOCK;
  }
  if (state.local_path_length >= sizeof(state.local_path)) {
    message.add("Invalid import path");
    return CALC_ERROR_IO;
  }
  const std::string_view path(state.local_path, state.local_path_length);
  if (!path.starts_with("csv/") || path.find("..") != std::string_view::npos) {
    message.add("Invalid import path");
    return CALC_ERROR_IO;
  }
  // Remove only our newly downloaded private copy, never the SD/SMB original.
  struct Cleanup {
    const CalcFilesApi *f;
    std::string_view path;
    ~Cleanup() { (void)f->remove(f->context, path.data(), path.size()); }
  } cleanup{api->files, path};
  if (state.bytes_total > 256 * 1024) {
    message.add("CSV exceeds 256 KiB import limit");
    return CALC_ERROR_NO_SPACE;
  }
  CsvFile file(api);
  csv::Info info;
  if (!file.open(path) ||
      !csv::inspect([&] { return file.get(); }, info, message)) {
    if (message.view().empty())
      message.add("Cannot read imported CSV");
    return file.exit ? CALC_ERROR_EXIT_REQUESTED : CALC_ERROR_IO;
  }
  file.close();
  Label x_label(102, {8, 62, 28, 24}, "X", style),
      y_label(103, {8, 102, 28, 24}, "Y", style),
      z_label(104, {8, 142, 28, 24}, "Z", style);
  ComboBox x(105, {42, 62, 270, 24}, style), y(106, {42, 102, 270, 24}, style),
      z(107, {42, 142, 270, 24}, style);
  std::array<std::string_view, csv::max_columns> labels{};
  std::array<std::string_view, csv::max_columns + 1> zlabels{};
  zlabels[0] = "None (2D)";
  for (unsigned i = 0; i < info.columns; ++i) {
    labels[i] = info.labels[i].view();
    zlabels[i + 1] = labels[i];
  }
  x.set_items({labels.data(), info.columns});
  y.set_items({labels.data(), info.columns});
  z.set_items({zlabels.data(), info.columns + 1});
  x.set_selected(0);
  y.set_selected(1);
  z.set_selected(info.mapping.three ? 3 : 0);
  CheckBox header(108, {8, 184, 304, 24}, "First row is a header",
                  info.mapping.header, style);
  Button apply(109, {8, 226, 304, 26}, "F1 Import mapped points", style);
  Label hint(110, {8, 268, 304, 40}, "Z None = 2D. Other columns ignored.",
             style);
  heading.set_text("CSV COLUMNS / X Y OPTIONAL Z");
  Form<10> form;
  form.add(heading);
  form.add(x_label);
  form.add(y_label);
  form.add(z_label);
  form.add(x);
  form.add(y);
  form.add(z);
  form.add(header);
  form.add(apply);
  form.add(hint);
  form.focus(109);
  (void)canvas.clear(background);
  (void)form.draw(canvas);
  (void)canvas.present();
  for (;;) {
    CalcInputEvent e{};
    e.struct_size = sizeof(e);
    r = api->input->poll_event(api->input->context, &e);
    if (r == CALC_ERROR_EXIT_REQUESTED)
      return r;
    if (r == CALC_ERROR_WOULD_BLOCK) {
      api->core->sleep_milliseconds(api->core->context, 10);
      continue;
    }
    if (r != CALC_OK)
      return r;
    const auto action = form.handle(e);
    if (action.action == Action::cancelled) {
      message.add("Import cancelled; points retained");
      return CALC_ERROR_WOULD_BLOCK;
    }
    if ((action.action == Action::activated && action.control_id == 109) ||
        (e.type == CALC_INPUT_EVENT_KEY_DOWN && e.key == CALC_KEY_MENU)) {
      csv::Mapping mapping{static_cast<unsigned>(x.selected_index()),
                           static_cast<unsigned>(y.selected_index()),
                           z.selected_index()
                               ? static_cast<unsigned>(z.selected_index() - 1)
                               : 0,
                           z.selected_index() != 0, header.checked()};
      import_stage = {};
      message = {};
      // The current document is replaced by the caller only after this
      // succeeds.
      if (file.open(path) && csv::load([&] { return file.get(); }, info,
                                       mapping, import_stage, message)) {
        auto base = path;
        const auto slash = base.find_last_of('/');
        if (slash != std::string_view::npos)
          base.remove_prefix(slash + 1);
        const auto dot = base.find_last_of('.');
        if (dot != std::string_view::npos)
          base.remove_suffix(base.size() - dot);
        unsigned n = 0;
        for (char c : base) {
          if (n == 31)
            break;
          import_stage.name[n++] = c >= 32 && c <= 126 ? c : '_';
        }
        if (!n)
          std::copy_n("Imported", 9, import_stage.name.data());
        return CALC_OK;
      }
      if (file.exit)
        return CALC_ERROR_EXIT_REQUESTED;
      if (message.view().empty())
        message.add("Could not read CSV");
      hint.set_text(message.view());
      file.close();
    }
    (void)form.draw_updates(canvas, background);
    (void)canvas.present();
  }
}
} // namespace feature

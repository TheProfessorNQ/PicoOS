#include "../../apps/feature-fit/src/document.hpp"
#include "app_ui_harness.hpp"
#include <filesystem>
#include <fstream>
namespace {
bool fitting{};
bool cancel_fit{};
unsigned fit_polls{};
bool csv_reading{}, csv_transfer{};
unsigned csv_requests{};
std::string csv_source;
CalcResult (*csv_poll)(void *, CalcInputEvent *);
CalcResult (*csv_open)(void *, const char *, std::size_t, std::uint32_t,
                       CalcFileHandle *);
CalcResult (*csv_close)(void *, CalcFileHandle);
CalcResult (*csv_stat)(void *, const char *, std::size_t, CalcFileInfo *);
void import_hook(CalcApi &api) {
  csv_reading = csv_transfer = false;
  csv_requests = 0;
  csv_source = static_cast<Harness *>(api.files->context)->files["csv/input.csv"];
  static CalcNetworkImportApi service{};
  service.struct_size = sizeof(service);
  service.context = api.files->context;
  service.request = [](void *c, const char *, std::size_t,
                       CalcNetworkImportHandle *h) -> CalcResult {
    ++csv_requests;
    static_cast<Harness *>(c)->files["csv/input.csv"] = csv_source;
    csv_transfer = true;
    *h = 1;
    return CALC_OK;
  };
  service.status = [](void *c, CalcNetworkImportHandle,
                      CalcNetworkImportStatus *s) -> CalcResult {
    csv_transfer = false;
    s->state = CALC_NETWORK_IMPORT_COMPLETED;
    s->result = CALC_OK;
    std::copy_n("csv/input.csv", 14, s->local_path);
    s->local_path_length = 13;
    s->bytes_total =
        static_cast<Harness *>(c)->files.at("csv/input.csv").size();
    return CALC_OK;
  };
  service.cancel = [](void *, CalcNetworkImportHandle) -> CalcResult {
    return CALC_OK;
  };
  service.release = [](void *, CalcNetworkImportHandle) -> CalcResult {
    return CALC_OK;
  };
  api.network_import = &service;
  api.capabilities |= CALC_CAPABILITY_NETWORK_IMPORT;
  auto *f = const_cast<CalcFilesApi *>(api.files);
  // On hardware f_mkdir reports ALREADY_EXISTS on every later import.
  // Exercise that persistent-folder path instead of always faking success.
  f->make_directory = [](void *, const char *, std::size_t) -> CalcResult {
    return CALC_ERROR_ALREADY_EXISTS;
  };
  csv_stat = f->stat;
  f->stat = [](void *c, const char *p, std::size_t n, CalcFileInfo *info) -> CalcResult {
    if (std::string_view(p,n)=="csv") {
      info->flags=CALC_FILE_INFO_DIRECTORY;
      return CALC_OK;
    }
    return csv_stat(c,p,n,info);
  };
  csv_open = f->open;
  csv_close = f->close;
  f->open = [](void *c, const char *p, std::size_t n, std::uint32_t flags,
               CalcFileHandle *h) -> CalcResult {
    csv_reading = std::string_view(p, n) == "csv/input.csv";
    return csv_open(c, p, n, flags, h);
  };
  f->close = [](void *c, CalcFileHandle h) -> CalcResult {
    csv_reading = false;
    return csv_close(c, h);
  };
  f->remove = [](void *c, const char *p, std::size_t n) -> CalcResult {
    static_cast<Harness *>(c)->files.erase(std::string(p, n));
    return CALC_OK;
  };
  auto *in = const_cast<CalcInputApi *>(api.input);
  csv_poll = in->poll_event;
  in->poll_event = [](void *c, CalcInputEvent *e) -> CalcResult {
    if (csv_reading || csv_transfer)
      return CALC_ERROR_WOULD_BLOCK;
    return csv_poll(c, e);
  };
}
CalcResult (*original_poll)(void *, CalcInputEvent *){};
CalcResult (*original_clear)(void *, CalcColor){};
CalcResult (*original_text)(void *, int, int, const char *, std::size_t,
                            CalcColor, unsigned){};
void hook(CalcApi &api) {
  auto *input = const_cast<CalcInputApi *>(api.input);
  auto *display = const_cast<CalcDisplayApi *>(api.display);
  original_poll = input->poll_event;
  original_clear = display->clear;
  original_text = display->draw_text;
  fitting = false;
  fit_polls = 0;
  input->poll_event = [](void *c, CalcInputEvent *e) -> CalcResult {
    if (fitting) {
      ++fit_polls;
      if (cancel_fit) {
        *e = key(CALC_KEY_BACK);
        fitting = false;
        return CALC_OK;
      }
      return CALC_ERROR_WOULD_BLOCK;
    }
    return original_poll(c, e);
  };
  display->clear = [](void *c, CalcColor color) -> CalcResult {
    fitting = false;
    return original_clear(c, color);
  };
  display->draw_text = [](void *c, int x, int y, const char *text,
                          std::size_t n, CalcColor color,
                          unsigned scale) -> CalcResult {
    if (std::string_view(text, n).starts_with("Fitting..."))
      fitting = true;
    if (std::string_view(text, n).starts_with("Fit cancelled"))
      fitting = false;
    return original_text(c, x, y, text, n, color, scale);
  };
}
void seed(CalcApi &api, bool three) {
  feature::Store store(api.files);
  require(store.init() == CALC_OK, "initialize empty feature library");
  feature::Document d;
  std::copy_n(three ? "Bore" : "Slot", 5, d.name.data());
  d.three = three;
  if (three) {
    for (unsigned z = 0; z < 3; ++z)
      for (unsigned i = 0; i < 12; ++i) {
        double t = 2 * feature::pi * i / 12;
        d.points[d.count++] = {4 + 2 * std::cos(t), -1 + 2 * std::sin(t),
                               static_cast<double>(z) * 4};
      }
  } else {
    for (unsigned i = 0; i < 24; ++i) {
      double t = 2 * feature::pi * i / 24;
      d.points[d.count++] = {(std::cos(t) >= 0 ? 5. : -5.) + 2 * std::cos(t),
                             2 * std::sin(t), 0};
    }
  }
  std::uint32_t id{};
  require(store.save(id, d) == CALC_OK && id == 1, "save feature");
}
void snapshot(const Frame &frame, const char *name) {
  std::filesystem::create_directories(FIT_SCREEN_DIR);
  std::ofstream out(std::filesystem::path(FIT_SCREEN_DIR) / name,
                    std::ios::binary);
  out << "P6\n320 320\n255\n";
  for (auto color : frame.pixels) {
    char b[]{static_cast<char>(color >> 16), static_cast<char>(color >> 8),
             static_cast<char>(color)};
    out.write(b, 3);
  }
}
} // namespace
int main() {
  Harness repeated;
  repeated.files["csv/input.csv"]="X,Y\n1,2\n3,4\n";
  repeated.configure_api=import_hook;
  repeated.events={key(CALC_KEY_FUNCTION_7),key(CALC_KEY_MENU),key(CALC_KEY_FUNCTION_2)};
  for(unsigned tab=0;tab<6;++tab) repeated.events.push_back(key(CALC_KEY_TAB));
  repeated.events.insert(repeated.events.end(),{key(CALC_KEY_CONFIRM),key(CALC_KEY_MENU),key(CALC_KEY_FUNCTION_2)});
  repeated.run();
  require(csv_requests==2,"F7 and focused CSV button both import with existing folder");
  snapshot(repeated.frames.front(),"title-orange.ppm");
  for (bool file_collision : {false,true}) {
    Harness blocked;
    blocked.files["csv/input.csv"]="X,Y\n1,2\n";
    blocked.configure_api=[file_collision](CalcApi &api) {
      import_hook(api);
      auto *f=const_cast<CalcFilesApi*>(api.files);
      if(file_collision) f->stat=[](void*,const char*,std::size_t,CalcFileInfo* info)->CalcResult {
        info->flags=0;return CALC_OK;
      };
      else f->make_directory=[](void*,const char*,std::size_t)->CalcResult {
        return CALC_ERROR_IO;
      };
    };
    blocked.events={key(CALC_KEY_FUNCTION_7)};
    blocked.run();
    require(csv_requests==0,"storage failure/file collision must not open picker");
    require(blocked.files.contains("csv/input.csv"),"storage failure preserves files");
  }
  for (bool wide : {false, true}) {
    Harness csv;
    csv.files["csv/input.csv"] =
        wide ? "Name,Z,X,Y,Note\nA,3,1,2,ok\nB,6,4,5,ok\n" : "X,Y\n1,2\n3,4\n";
    csv.configure_api = import_hook;
    csv.events = {key(CALC_KEY_FUNCTION_7)};
    if (wide) {
      csv.events.insert(csv.events.end(),
                        {key(CALC_KEY_TAB), key(CALC_KEY_RIGHT),
                         key(CALC_KEY_RIGHT), key(CALC_KEY_TAB),
                         key(CALC_KEY_RIGHT), key(CALC_KEY_RIGHT),
                         key(CALC_KEY_TAB), key(CALC_KEY_LEFT)});
    }
    csv.events.push_back(key(CALC_KEY_MENU));
    csv.events.push_back(key(CALC_KEY_FUNCTION_2));
    csv.run();
    require(!csv.files.contains("csv/input.csv"),
            "temporary CSV removed after import");
    Harness check;
    check.files = csv.files;
    check.configure_api = [wide](CalcApi &api) {
      feature::Store s(api.files);
      feature::Document d;
      require(s.init() == CALC_OK && s.load(1, d) == CALC_OK,
              "CSV feature saved through real app");
      require(d.count == 2 && d.three == wide && d.points[0].x == 1 &&
                  d.points[0].y == 2 && d.points[0].z == (wide ? 3 : 0),
              "CSV mapping correct in saved feature");
    };
    check.run();
    snapshot(csv.frames[wide ? 3 : 3],
             wide ? "csv-mapping-wide.ppm" : "csv-mapping.ppm");
  }
  Harness editing;
  for(bool cancel_mapping:{false,true}) {
    Harness preserved;
    preserved.files["csv/input.csv"]=cancel_mapping?"X,Y\n1,2\n":"1,2\n3,4,5\n";
    preserved.configure_api=[](CalcApi& api){seed(api,false);import_hook(api);};
    preserved.events={key(CALC_KEY_FUNCTION_5),key(CALC_KEY_CONFIRM),key(CALC_KEY_FUNCTION_7)};
    if(cancel_mapping) preserved.events.push_back(key(CALC_KEY_BACK));
    preserved.events.push_back(key(CALC_KEY_FUNCTION_2)); preserved.run();
    require(!preserved.files.contains("csv/input.csv"),"failed/cancelled CSV private copy removed");
    Harness verify; verify.files=preserved.files;
    verify.configure_api=[](CalcApi& api){feature::Store s(api.files);feature::Document d;
      require(s.init()==CALC_OK && s.load(1,d)==CALC_OK && d.count==24 && std::string_view(d.name.data())=="Slot","cancel/error preserves current feature");
    }; verify.run();
  }
  editing.configure_api = hook;
  editing.type("Sample");
  editing.events.push_back(key(CALC_KEY_FUNCTION_3));
  editing.type("1.25");
  editing.events.push_back(key(CALC_KEY_CONFIRM));
  editing.events.push_back(key(CALC_KEY_RIGHT));
  editing.type("-2.5");
  editing.events.push_back(key(CALC_KEY_CONFIRM));
  editing.events.push_back(key(CALC_KEY_FUNCTION_2));
  editing.run();
  only_page_entries_clear(editing, {0});
  snapshot(editing.frames.back(), "editor.ppm");
  require(editing.files.contains("f00000001.fit"), "editable point set saved");
  Harness reopen;
  reopen.files = editing.files;
  reopen.configure_api = [](CalcApi &api) {
    hook(api);
    feature::Store store(api.files);
    require(store.init() == CALC_OK, "reopen index");
    feature::Document d;
    require(store.load(1, d) == CALC_OK && d.count == 1 &&
                d.points[0].x == 1.25 && d.points[0].y == -2.5,
            "grid commits correct XY values");
    // Collection larger than an in-memory page, including an interrupted index
    // save.
    for (unsigned i = 0; i < 40; ++i) {
      std::uint32_t id{};
      require(store.save(id, d) == CALC_OK, "append beyond one library page");
    }
  };
  reopen.events = {key(CALC_KEY_FUNCTION_5), key(CALC_KEY_FUNCTION_4),
                   key(CALC_KEY_FUNCTION_3), key(CALC_KEY_BACKSPACE)};
  reopen.run();
  require(reopen.files.size() == 42,
          "41 features plus small index, no collection cap");
  require(same_content(reopen.frames[1], reopen.frames[3]),
          "library paging roundtrip");
  snapshot(reopen.frames[1], "library.ppm");
  for (bool three : {false, true}) {
    Harness h;
    h.configure_api = [&](CalcApi &api) {
      seed(api, three);
      hook(api);
    };
    h.events = {key(CALC_KEY_FUNCTION_5), key(CALC_KEY_CONFIRM),
                key(CALC_KEY_MENU),       key(CALC_KEY_DOWN),
                key(CALC_KEY_UP),         key(CALC_KEY_FUNCTION_3),
                key(CALC_KEY_BACK)};
    h.run();
    require(fit_polls > 0, "fitting yields to OS input");
    require(h.frames[4].clears == 0 && h.frames[5].clears == 0,
            "fit method changes do not clear screen");
    require(same_content(h.frames[3], h.frames[5]),
            "least squares restored after alternative selection");
    snapshot(h.frames[3], three ? "cylinder.ppm" : "slot.ppm");
  }
  Harness cancel;
  cancel_fit = true;
  cancel.configure_api = [](CalcApi &api) {
    seed(api, false);
    hook(api);
  };
  cancel.events = {key(CALC_KEY_FUNCTION_5), key(CALC_KEY_CONFIRM),
                   key(CALC_KEY_MENU)};
  cancel.run();
  cancel_fit = false;
  require(cancel.frames.back().clears == 0,
          "cancel stays in editor without clearing it");
  Harness recovery;
  recovery.files = editing.files;
  recovery.files.erase("library.idx");
  recovery.configure_api = [](CalcApi &api) {
    hook(api);
    feature::Store s(api.files);
    require(s.init() == CALC_OK && s.count == 1,
            "recover feature-first interrupted creation");
  };
  recovery.run();
  Harness corrupt;
  corrupt.files = editing.files;
  corrupt.files["f00000001.fit"][25] ^= 1;
  corrupt.configure_api = [](CalcApi &api) {
    hook(api);
    feature::Store s(api.files);
    require(s.init() == CALC_OK, "intact index");
    feature::Document d;
    require(s.load(1, d) != CALC_OK, "CRC rejects modified data");
  };
  corrupt.run();
  std::cout << "Feature UI partial redraw, grid edits, paging, fits, "
               "cancellation and recovery PASS\n";
}

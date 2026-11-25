#pragma once
#include <calc/wifi_profiles.hpp>
namespace calc::app {
// Called only by the shell/startup owner, never the background network task.
struct WifiStore {
    static CalcResult load(void*, void*, std::size_t, std::size_t&);
    static CalcResult replace(void*, const void*, std::size_t);
    static CalcResult replace_named(const char*,const void*,std::size_t);
    static CalcResult recover_named(const char*);
};
}

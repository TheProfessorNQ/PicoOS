#pragma once
#include "app/usb_file_store.hpp"
#include <calc/store_files.h>
namespace calc::app::app_store {
CalcResult inventory(CalcStoreItem *, std::size_t);
CalcResult install(UsbFileStore &, const uint8_t *, const char *, uint32_t, const uint8_t *, uint32_t);
} // namespace calc::app::app_store

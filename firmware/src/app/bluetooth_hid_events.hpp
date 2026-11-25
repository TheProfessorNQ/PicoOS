#pragma once
#include <cstdint>
#include <span>
namespace calc::app::bluetooth {
// Bluetooth HCI Encryption Change: event, length, status, handle LE16,
// encryption-enabled. Unlike BTstack SM events, handle starts at byte 3.
inline constexpr std::uint8_t encryption_change_event=0x08;
inline bool hid_encryption_lost(std::span<const std::uint8_t> event,std::uint16_t connection) {
    return event.size()==6 && event[0]==encryption_change_event && event[1]==4 &&
        (static_cast<std::uint16_t>(event[3]) | static_cast<std::uint16_t>(event[4])<<8U)==connection &&
        (event[2]!=0 || event[5]==0);
}
}

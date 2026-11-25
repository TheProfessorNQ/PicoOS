#pragma once

// Everyday standard-board beta profile. Package integrity, ABI, allocation and
// fault-recovery checks remain mandatory; fixture identity is not required.
// Reuse the storage build cache; everyday also admits Wi-Fi printing/SMB.
// Bluetooth services are included by the everyday build command and follow
// saved permission/on-demand policy. Shared PSRAM still needs a hardware profile.
#define PICOOS_EVERYDAY_FIRMWARE 1
inline constexpr char fixture_launch_mode[] = "everyday";

#pragma once
#include "app/device_exchange.hpp"
#include "app/network_worker.hpp"
namespace calc::app {
CalcResult run_smb_validation(Files&, SdExchangeProvider&, SmbClient&,
                             shares::Manager&, DeviceExchange&, NetworkWorker&, NetworkTime&,
                             const CalcApi*);
}

#pragma once
#include "app/device_exchange.hpp"
#include "app/network_worker.hpp"
namespace calc::app {
CalcResult run_shared_validation(Files&,SdExchangeProvider&,DeviceExchange&,NetworkWorker&,const CalcApi*);
}

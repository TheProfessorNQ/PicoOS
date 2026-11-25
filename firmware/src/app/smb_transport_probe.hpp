#ifndef CALC_FIRMWARE_APP_SMB_TRANSPORT_PROBE_HPP
#define CALC_FIRMWARE_APP_SMB_TRANSPORT_PROBE_HPP

namespace calc::app {

// Build-only symbol-retention probe for the combined FreeRTOS/SMB measurement.
// Production code must replace this with the bounded asynchronous transport.
[[nodiscard]] bool smb_transport_link_probe(bool execute);

}  // namespace calc::app

#endif

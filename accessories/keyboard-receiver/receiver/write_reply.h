#pragma once

// S140 requires an attribute update for an authorized write. A successful
// HID submission alone doesn't complete the central's ATT request.
template<class Write, class Reply, class Authorize, class Abort>
static void finishReceiverWrite(uint16_t handle, const Write& request, Reply& reply,
                                Authorize authorize, Abort abortLink) {
  auto& write = reply.params.write;
  write.update = 1;
  if (write.gatt_status == BLE_GATT_STATUS_SUCCESS) {
    write.offset = request.offset;
    write.len = request.len;
    write.p_data = request.data;
  }
  if (authorize(handle, &reply) != NRF_SUCCESS) abortLink(handle);
}

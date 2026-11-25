# Coordinated Monday software candidate — 2026-11-21

Scope: standard Pico 2 W only. All three requested software/preparation items
are complete. No device was accessed or flashed during this session. This is
not physical acceptance of the new STM32 or Bluetooth behavior.

## Completed work

- Normal shutdown: Settings entry and separately sequenced, admitted controller
  short-power-button request; cooperative foreground exit, user confirmation,
  joined worker cancellation, service/file close and SD synchronization before
  tokenized power commit. Cancel restores the launcher. Stock long-press behavior
  remains intact; RTC, soft-off and STOP retain explicit physical admission gates.
- Everyday Bluetooth: saved enable permission, pairing/code confirmation, aliases,
  rename/forget, bounded discovery and partial redraw. Public ABI0.25 provides
  named-host keyboard, pointer and consumer reports with bounded backpressure,
  subscription/status reporting and cleanup. Keyboard offers USB or a selected
  Bluetooth host. Generic app-defined GATT remains independent of MODUS.
- Coordinated installation: full 1.5 MiB resident reservation/layout4, matching
  ABI0.25 packages, controller protocol1.3/build0x53540106, combined initial
  resident/application image and a separate subsequent PCU. Clean installation
  intentionally resets disposable Pico flash state; it does not format SD.

## Verification

- Final host suite: **186/186 passed**, 121.12 seconds.
  `build/monday-host-tests.log`. Includes actual ATT transport/public HID calls,
  saved-peer selection, permissions, asynchronous radio transitions, input and
  shutdown framing, app cleanup, controls, update/recovery and package validation.
- All **27 native applications** rebuilt for ABI0.25, passed stack checks and
  strict package validation. `build/monday-apps-final-build.log` and
  `build/monday-package.log`.
- Standard combined Pico firmware Release cross-build passed flash, stack,
  allocator/flash safety and reservation checks: `build/monday-combined-build.log`.
- STM32 stock-derived relocated application cross-build passed: 50,696 bytes of
  56,320 available; globals 3,608 bytes. `build/monday-stm32-build.log`.
  Resident updater build passed: 6,340 bytes of 8,192, BSS 8 bytes.
  `build/monday-resident-build.log`.
- Clean UF2 generator: three tests passed, covering complete flash reconstruction,
  malformed/incomplete/duplicate/out-of-bounds blocks and SDK prefix preservation.
- Independently decoded the actual clean UF2: every original payload preserved,
  every other flash page erased, all 16,384 ARM blocks and SDK prefix correct.
  Checked PCU header/payload CRCs, build identity and byte-for-byte agreement with
  the combined controller image. All **40 manifest entries** match their hashes;
  11 personal apps and 16 diagnostics; no automatically staged PCU under SD.
  `build/monday-package-verification.log`.
- Keyboard simulator image inspected at `build/monday-keyboard.png`; host UI tests
  cover USB and a fake Bluetooth host. This does not establish physical pairing.

## Exact artifacts

Package: `outputs/PicoOS Monday Candidate - 2026-11-21`.
Read its `START HERE.md`; the complete file manifest is `SHA256SUMS`.

| Artifact | Bytes | SHA-256 |
|---|---:|---|
| Pico resident BIN | 1,210,772 | 836011ACF8B6105AB8373D5A1BF17DBB75C87FAE17F6ACB69AA5AED3EF7B299B |
| Same-layout update UF2 | 2,422,272 | E61C1030E4C835445D4F76019D3EC393A1A7D498F16A7667E1A122A6AE728C2B |
| Clean-install UF2 | 8,389,120 | 6E93AD043C1B42BE2F85B014A43CE002B9FEBB8E47D51A3F00E515445F85DDC7 |
| Combined STM32 initial BIN | 65,536 | 6B60560ADA4A29D27AE2A69134E64DA8D33A4CA111CABE40B346FE7B620F5C9B |
| STM32 application PCU | 50,736 | 21782634CA387EDABD67ADF30CED4338D83AF2BAF77DBB9FCC7DA91749078634 |

Resident libc headroom: **49,296 bytes**, above the unchanged 49,152-byte build
floor. This is a link-time margin, not a runtime high-water result. Dynamic GATT
and active service allocations still need the grouped physical memory check.
The UF2 file sizes include container overhead, not additional flash consumption.

Previously published everyday UF2 remains
`CFC4F738BAB4F079371758F79183891C2CCA33F25FD45FB85378B8D137467632`;
previous RTC controller image remains
`66AFD3356A60B6DE63579A4321FC415A1FCBDF5976080AC2B235688792FA54F6`.

## Remaining physical acceptance

Use the three grouped passes in [Monday installation](../docs/MONDAY_INSTALLATION.md):
controller/input/RTC/power, Bluetooth/interoperability/memory, and resident update
recovery. Exact-unit factory recovery must precede the initial controller write.
Unproven power/STOP features stay disabled. No automatic host selection, mandatory
pairing for generic GATT, or simultaneous HID/GATT owner was introduced. Bluetooth
Keyboard currently has no host LED feedback. No Plus build or unrelated repeated
app/pin/defrag acceptance is required for this standard-board candidate.

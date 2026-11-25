# Bluetooth application integration — 2026-11-21

Scope: standard Pico2W, build/host verification only. No PicoCalc access, flash,
pairing, host input injection, network changes or published-output replacement.
Supersedes the one-ATT-profile-per-boot/software-gap checkpoint in
`MODUS_BLE_2026-11-21.md`. Physical Bluetooth acceptance is not claimed.

## Implemented

- Stable combined HID/Nordic-UART GATT and resident range handlers. One active
  owner/physical connection. Open data attributes stay unpaired; HID reports
  retain authenticated selected-host requirements. Static HID report-map reads
  remain valid even in the data-only shell candidate. No database replacement.
- Pinned HIDS helpers emit5/7-byte internal events with an incorrect length4
  field. A separate trusted helper callback checks exact subtype sizes; HCI/SM
  radio packets still use strict packet-length validation. No dependency patch.
- ABI0.23 `CalcBleDataApi`: copied advertising/name, start/stop, status/events,
 20-byte notifications/read value, bounded backpressure, explicit disconnect and
 close. Session/link generations reject stale activity. Normal app return/F10
  cleanup is bound through real Services in the opt-in shell candidate.
- Virtual central and explicit timed emulator scripts, trace bytes, no real
  radio. A script binds to its first session and cannot inject into a later app.
  READ and DRAIN observe independent readable and notification data. No MODUS
  framing, production name/manufacturer bytes or PC behavior invented.
- BLE Data Check diagnostic,11,804-byte hybrid package, provides a labelled
  unpaired echo fixture and partial text/status repaint. Bundle routes it to
  Diagnostics. Simulator screenshot inspected: text/layout correct, no overlap.
- One HCI connection instead of two saves1328B. Three dynamic L2CAP channels
  instead of six retain room for a single legacy peer's SDP/control/interrupt;
  BLE ATT/SM use fixed channels. Data queues remain32 events/16 TX chunks.
  Cold Bluetooth management and Wi-Fi profile code use size optimization;
  radio/display hot paths and flash layout remain unchanged.
- Package validator reuses metadata/icon scratch storage. Same validation and
  read-error behavior; Debug ARM frame4248→3920B, Release3488→3176B, below4096B.

## Verification

- Full host suite: **186/186 passed**,162.38s, including actual diagnostic app
  through simulator and scripted peer. After the final static-descriptor fallback,
  **10/10 Bluetooth suites passed** again, including real pinned ATT/HIDS parser.
- All **27** in-repository native packages rebuilt for ABI0.23, validated and
  app stack/budget checks passed. Host DLL registry rebuilt too.
- Data candidate, ordinary shell, controller-maintenance RP candidate and radio
  lab cross-build. Shell stack, SRAM flash-worker, allocator synchronization,
  scratch-bank boundaries, libc reserve and hard flash-boundary checks pass.
- Exact virtual trace: CONNECT; SUBSCRIBE; WRITE0102; notification `2:0102`;
  independent READ `2:0102`; DISCONNECT. No automatic PC connection or real input.
- Actual adapter test covers data→secure selected HID→data with one ATT init,
  inactive-profile write refusal, unpaired attributes, TX flow control including
  inline callbacks, RX overflow, stale links and app-exit/power-off cleanup.

Logs: `build/bluetooth-integration-20261121/host-final-tests.log`,
`descriptor-tests.log`, `apps-final.log`, `firmware-data-accepted-build.log`,
`ordinary.log`, `controller-rp.log`, `lab-final.log`. Screenshot:
`build/bluetooth-integration-20261121/ble-data-check.png`.

| Build-only artifact | BIN bytes | libc reserve | UF2 SHA-256 |
|---|---:|---:|---|
| `build/firmware-pico2w-validation-storage-capture-bluetooth-data/picoos.uf2` | 1176996 | 49312 | C66AD64D0AFC44DADC707125BE096B1BE3C1207DA95D6B79ADE9A1DFCDA50FEF |
| `build/firmware-pico2w-validation-storage-capture/picoos.uf2` | 1158996 | 51072 | F37973B0BAD331D18CF51786B92DC4B5F0CD1864B7891838B72B963EF5AA8D73 |
| `build/firmware-pico2w-validation-storage-capture-controller-update/picoos.uf2` | 1166652 | 51072 | A9CFD007F8191C8462E8D9EC3C0AEB840A3C9BE3689A44994718B118E9AF9487 |
| `build/bluetooth-lab-pico2w/picoos-bluetooth-lab.uf2` | 540660 | separate lab | 5076B35DA4469ECEF2CA9C1F6352CBD5C9A9B8F64D47FA9D490894BACE956BC1 |

BLE Data Check package SHA:
`5D9EBB7301F070FC5AF521221AF78D11BD846E665BD7A3D129B8510E2E484C0C`.
Adapter fixed ARM object1640B. Data candidate has604B engineering flash margin,
2652B before the journal boundary, and160B over the48KiB libc admission minimum.
These are build margins, not runtime high-water measurements. Public HID and
combined controller/data growth need fresh footprint work before admission.

Published everyday output remains
`CFC4F738BAB4F079371758F79183891C2CCA33F25FD45FB85378B8D137467632`;
published controller RTC candidate remains
`66AFD3356A60B6DE63579A4321FC415A1FCBDF5976080AC2B235688792FA54F6`.
No STM32 source or controller image was changed by this session.

## Build notes and remaining work

Use Release for device candidates/apps. The initial default-Debug candidate
revealed the validator frame issue fixed above. Default-Debug app rebuilding
also hit an existing BOOTP/common text-line reference to `std::terminate()`;
that freestanding Debug configuration remains a separate tooling issue. Final
packages were built with `build/apps-pico2w` configured Release and the current
host-debug packer; Release artifacts, not the failed Debug output, were validated.

Software next: public HID app output/target binding and ordinary Bluetooth
Settings/admission; measure combined controller/data/HID footprint rather than
assuming separate candidates fit together. General foreground/power-button
shutdown remains as documented in `SHUTDOWN_SERVICE.md`. Source ABI0.23 requires
coordinated package installation; published0.22 firmware/packages are unchanged.

Physical next, grouped: current PC's discovery/service caching with combined
database, unpaired MODUS writes/reads/notifications, actual pacing/long messages,
disconnect/reconnect/F10, and Wi-Fi coexistence/runtime memory. Need existing
MODUS identity/framing details before writing its real app. Controller recovery,
RTC/power/wake/current and charging gates remain separate. No repeated accepted
storage/pinning/defrag test matrix is requested.

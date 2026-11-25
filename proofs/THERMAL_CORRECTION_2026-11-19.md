# Thermal Adjust correction and draft preservation — 2026-11-19

Human testing found three issues in 0.3.0: changing UUT temperature erased an
uncommitted nominal; corrections used nominal rather than actual length; the
result lacked deviation from nominal. This is a failed acceptance check followed
by a targeted fix, not evidence that all Thermal workflows had already passed.

## Implemented in 0.4.0

- Commit edited worksheet fields on focus departure (Tab/Alt+Tab, arrows,
  F2–F5, material/Setup shortcuts), as well as Enter. Invalid drafts retain
  focus/text with an error. Untouched empty fields can be skipped.
- Both first-order expansion terms use measured length. Nominal affects only
  deviation, defined as adjusted measurement minus nominal.
- Retained result labels show adjusted, signed correction and signed deviation;
  unchanged labels and unrelated controls remain steady. Settings schema stays
  unchanged; measured remains a session-only value.

## Verification so far

- Model and UI host suites pass (2/2): unequal measured/nominal, independent
  nominal changes, positive/negative/zero deviation; draft focus commits,
  invalid-draft retention, persisted nominal and secondary-form transitions;
  existing damage, incremental/full restoration and popup checks.
- Standard native package validates: 155,228 bytes; XIP 75,776; SRAM code
  75,564; app RAM 21,512 (20 KiB stack). Stack estimate 10,240 entry +352 helper
  +8,192 headroom fits 20,480. Portable Windows module built successfully.
- Fresh device settings backup SHA256:
  9CA8B9DD55ED4AF146F426755D6098015F06BBA7055BEF22094230DAABDDC603.
  Old native package backup SHA256:
  F4653BE8581854874AE62A6989601518B04560C1389627CEBCF34866E73E77CD.
  Backups/logs: build/thermal-correction. Preserve user settings during deployment.

## Device deployment

Exact package SHA256 A88BFC58E25179F8C4D59D55D6C3334432AA6E261DE7E40830F03F4CF842B1E3
uploaded and verified through PFT while user confirmed launcher visible.
Matching storage remote image:
11A292ECB086BC211F15E69D8BA4349519F7CF3E47BF90AFB39CF7F61253D3DE.
Nonremote: 77AB47B606B88268C78F5607CF3EEEDF1D9954E02FFE21FB6FE55B37A9AD01B2.
Both builds pass resident flash/RAM/stack gates. Sizes/margins unchanged:
remote BIN1,076,832 B/libc49,392 B; nonremote1,073,744 B/libc50,984 B.

Full flash saved before/after loading and verification. Preserved region from
offset0x120000 is byte-identical by SHA256:
F7C2869E2C157143D7E3FA3B9194CD28C64B7A16D053D3E0DF143BC2B96488F9.
Calculator Slot2 remains untouched. Startup display/keyboard/radio/storage ready,
fault0/safe_mode=no; launcher captured. Thermal settings downloaded after update
and hash matches the fresh before-update backup exactly. No private data writes.

Portable Windows module/native catalog refreshed; all51 archive entries verified,
live emulator data preserved/excluded. Emulator ZIP SHA256:
2C0FAC974FB3FC9082051F0D2DC4881804A93C7222AE890D9D7C4867D08A7864.

Human recheck requested: nominal100mm, UUT30C, instrument20C, measured101mm,
using F-key moves without Enter between fields. Expected adjusted100.9884mm,
correction−0.0116mm, deviation+0.9884mm for stored gage-steel CTEs. User replied
"good": this named physical check, including no whole-screen flicker, passes.
No serial client was active during the check. Test values were entered by the
user and are intentionally retained; do not restore the pre-test settings over
their current state. Subsequent requested check is Gage New form/cancel.

Storage/Controls archive aliases initially published with38 verified entries and
17 packages, SHA256 A994BB37339B3248B4CD764A2C7ADB43A22E50099ADA9BA84DBAFECB5EB4A9DA.
Documentation-only acceptance refresh follows; binaries are unchanged.

Final documentation-refreshed storage/Controls archive SHA256:
C61C348D599C13C7C3B9CEA9DF668671214379D1220B4D7D8CA5595EB6E9F264.
All38 entries/17 packages verified; UF2/package binaries unchanged.

Final session checkpoint: documentation includes subsequent Gage/TCP/SSH named
physical form checks. Published storage/Controls archive SHA256 is now
40FA3332FB514371C770CF643D984F5A30726FD8E84CB38070241836540E8294
(38 entries/17 packages verified). This supersedes the two documentation-only
archive hashes above; firmware and app binaries remain unchanged. Calc at
launcher after user's SSH F10 exit; no serial client or build active.

# PicoOS Shell Controls

These controls describe the cross-built device shell. They still require
physical confirmation on the user's PicoCalc.

## Launcher

| Control | Action |
|---|---|
| Arrow keys | Move the selection. In list view, Left/Right move one page. |
| Enter | Open a folder, request an app launch, open the Settings system tile, or activate a setting. |
| Tab | Show or close the selected app's details. |
| Backspace | Remove one search character. At an empty search, do nothing. |
| Escape | Clear the search or leave the current folder/screen. |
| Printable keys | Filter the current section by a case-insensitive name substring. |
| F1 | Toggle hardware diagnostics. |
| F2 | Switch between the 3x2 icon grid and compact list. |
| F3 | Cycle All, Favorites, and Recent sections. |
| F4 | Add or remove the selected app from Favorites. |
| F5 | Open settings. |
| F6 (Shift then F1) | Open App Storage. |

The top-right `CAPS`/`abc` badge shows the factory controller's Caps Lock state;
`CAP?` means that state could not be read. In App Storage, changing selection
repaints the old/new rows; crossing a page boundary repaints the list area.
Storage contents are refreshed after operations, and returning from Diagnostics
restores the screen. Flash-write validation gates are unchanged.

Folders appear only in All. Favorites and Recent resolve saved app identities
across the entire `/apps` tree, regardless of the folder open in All; Escape
returns to that All folder. Recent apps retain launch order; Favorites and All
are alphabetical. An orange `*` marks favorite apps in both grid and list views.
Invalid packages remain visible in All so their rejection can
be inspected, but they cannot launch. A red `!` and the details screen identify
duplicate application IDs or an incomplete whole-tree identity audit; both are
blocked to protect application-owned data. The lower-right clock shows `--:--`
until time has been set or synchronized.

Settings is a resident system tile at the beginning of the root All view. It is
not a `.capp`, cannot be moved or favorited, and remains available even when the
SD card contains no applications. F5 opens the same screen directly.

## Settings

Up/Down selects a row. Left/Right changes launcher view, backlight brightness,
the 15–600 second idle dim timeout, or UTC offset. Enter on Date and Time opens
a 12-digit editor in
`YYYY MM DD HH MM` order; PicoOS inserts punctuation and rejects impossible
dates. Enter on Clear Recents clears only history, not Favorites. F5 or Escape
closes settings. Basic Settings edits apply immediately and are saved together
when F5 or Escape closes the screen, through an interrupted-write-recoverable
transaction on the SD card. Exit Settings before powering off to retain edits.
The footer says "SAVE AND CLOSE"; a failed save is shown on the launcher and
retained for retry by reopening and closing Settings. Adjustments repaint only
the changed value; moving focus repaints the old and new selected rows.
On the factory-controller path, BRIGHTNESS controls the keyboard backlight.
LCD brightness is separate and is not changed by this setting.

Enter on Printers to open the saved-printer screen. Scan is the first action;
saved profiles follow, with `*` marking the default. A profile detail screen can
make it default, cycle only the languages and paper sizes the discovered profile
supports, or remove it after an explicit confirmation that defaults to No.
Backspace does nothing on these non-text screens and Escape goes back. The
Windows simulator exposes this complete profile-management UI now; its Scan
action performs bounded discovery only on active Wi-Fi interfaces. It combines
IPP/IPPS identity, exact advertised or queried page-language capabilities, and
a live port-9100 check before saving anything; one qualified printer becomes the
default automatically. The device shell now exposes the same durable profile
controller and stores its catalog at `/picoos/printers.pprf`; until its CYW43
backend is implemented and gated, selecting Scan explicitly reports that device
discovery is not enabled and no print capability is advertised.

Enter on Update Status to compare the running firmware with
`/picoos/release.info` from the SD bundle. The screen reports Current, Available,
Older, Incompatible, missing metadata, or an invalid/I/O state. This is an
informational safety check only; resident firmware updates remain manual UF2
copies through BOOTSEL.

After the configured idle interval PicoOS turns off the keyboard backlight but
keeps the shell and keyboard running. The first key restores the light and
performs its normal action immediately; typing, shortcuts, holds and releases
are never swallowed merely because the keyboard light is off. Deep sleep is not enabled before
physical current draw and wake behavior are tested.

## Wi-Fi and optional network time

Open **F5 → WI-FI** to add, edit, connect to, prefer or forget up to eight saved
networks. Adding your home network preserves your work network. Use the Wi-Fi
enabled checkbox to switch networking off without forgetting profiles. See
[WIFI_SETUP.md](WIFI_SETUP.md) for controls and automatic fallback behavior.

PicoOS works with no network and never invents a date. Connecting enables
automatic time synchronization. The old SD configuration can still seed the
first profile when no saved catalog exists:

```text
ssid=Your Wi-Fi name
password=Your Wi-Fi password
ntp_server=pool.ntp.org
```

The password may be empty for an open network. The parser rejects unknown or
duplicate keys, control characters, oversized fields, and files over 1,536 bytes.
Connection is asynchronous so a missing network does not delay the launcher.
After DHCP succeeds, SNTP updates the RP2350 always-on clock hourly. Credentials
remain recoverable from removable media. Once imported into `wifi.pwif`, use
Settings to disable or forget networks; changing `wifi.cfg` does not replace
the saved catalog.

An optional SMB file-transfer root can be declared in the same file:

```text
smb_server=nas.example.net
smb_share=Exports
smb_user=picoos
smb_password=Your SMB password
smb_domain=WORKGROUP
smb_root=Reports
```

`smb_server`, `smb_share`, and `smb_user` are required as a group. The password,
domain, and root are optional; an empty root means the share root. The root is
relative and cannot contain `.`/`..` components or backslashes. SMB import and
export are not yet enabled in production firmware: these fields currently
establish and validate their configuration contract for the experimental
backend. On the first successful load, this single entry seeds an empty
`/picoos/shares.pshr` catalog. The catalog can hold eight named profiles and
PicoOS opens only the selected profile when an app requests a transfer. The
OS-owned import/export picker always also offers **Shared**, backed by the
public SD directory `/shared`. Structured shared records use the separate
private OS directory `/picoos/records`. The Settings add/edit/test screen is
available under F5 → FILE SHARES.
Both Wi-Fi and SMB passwords are recoverable from the removable card. Use a
dedicated non-administrator SMB account restricted to the configured root.

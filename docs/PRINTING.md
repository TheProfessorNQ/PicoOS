# PicoOS Documents and Network Printing

## Canon discovery and IPP raster printing (2026-11-26)

Settings recognizes Canon's `_canon-chmp._tcp` announcement alongside the
standard printer services. It uses an advertised plain IPP queue when present.
For a CHMP-only announcement it queries port 631 at `/ipp/print`. CHMP
identifies the device. Print-Job goes to the queue that answered the capability
query. Discovered printers without a usable output format appear as
`UNSUPPORTED` and cannot become the default. An IPPS-only service requires
another usable transport to print with this release.

The resident Print API accepts the same page commands from apps. For a PWG
Raster printer it stages a compressed raster stream on SD and submits it as
`image/pwg-raster` in an IPP Print-Job. The OS checks the printer's response
before reporting success. This confirms job acceptance. Paper output is a
separate check. A failed submission is never automatically repeated.

The renderer draws one point-high strip at a time and expands it to the selected
printer resolution. It supports Letter, Legal and A4, sRGB and grayscale,
and up to 88 drawing commands and 1,536 UTF-8 text bytes per page. Exceeding
the page budget returns a capacity error. The user's TR7020a reported JPEG,
URF, PWG Raster and generic octet-stream. Only PWG Raster qualifies it for
printing in PicoOS. Physical acceptance on that printer is pending.

## Earlier hardware evidence

**Current activation (2026-11-20):** Wi-Fi printing is enabled in everyday
F959C76A alongside SMB and existing Ethernet support. The complete SMB matrix
passes, and print capture before/after everyday integration matches the accepted
16,644-byte PDF reference exactly. Saved printer profiles are unchanged. This
session sent no paper jobs; prior physical PDF/PostScript acceptance remains
the physical-printer evidence. Older restricted/gated statements below are
historical. See [current proof](../proofs/SMB_BOUNDED_2026-11-20.md).

Status: **All four bounded output renderers, durable printer-profile manager,
ABI 0.14 resident print-job service, and simulator end-to-end raw-TCP pipeline
are implemented. Restricted integrated discovery on the user's PicoCalc now
saves two real profiles with successful raw-port and IPP capability probes;
profile/default persistence and native PDF creation pass. Morning paper
inspection FAILED: the Brother printed "Unsupported PDF data: 1177", PDF
commands and blank sheets. TCP acknowledgement did not prove page acceptance.
Later supervised PostScript diagnostic and native app Print-button checks pass.
Controlled PDF retests also pass: minimal and unchanged captured PDFs from the
PC, then the diagnostic from the unchanged current Calc firmware. The original
failure remains unexplained; do not claim a writer fix or universal acceptance.
No more paper is needed for this comparison. Future test pages should use an
outlined header with dark text on white, avoiding large blue toner fills.
Current integrated capture to a PC matches the valid 16,644-byte reference PDF
exactly; it does not explain the earlier printer rejection. PRINT_CANCEL now
uses only the configured PC endpoint, because opening even an empty connection
to the physical default could have printer side effects. See
`../proofs/PRINT_FAILURE_2026-11-17.md`; broader resilience remains under test (see
`../proofs/PRINTING_PICOCALC_2026-11-16.md`).
The resident Windows Settings route now performs bounded
Wi-Fi mDNS/DNS-SD discovery, IPP capability inference, live raw-port
qualification, durable profile/default management, and PDF Maker presents live
progress with Escape-to-cancel. A loose standard
Pico 2 W has physically sent successful PDF, PostScript, PCL5e, and plain-text
jobs over Wi-Fi to one port-9100 printer, and exact independent PC-listener
checks passed for 4/256/16 KiB connections including reconnect. The Windows
scanner has also discovered and profiled that real printer. The production
device shell now contains the same durable profile controller, atomic SD
catalog, bounded CYW43/lwIP mDNS/IPP discovery path, persistent-SD spooler,
and acknowledgement-aware raw TCP transport. They cross-build for both boards
behind one locked activation/capability gate; no device build advertises
printing until this production path passes live hardware and resilience
gates.**

## Product boundary

Wi-Fi now reconnects independently of the foreground, with bounded attempts and
backoff. A detected radio outage invalidates an active print socket even if the
link is already back by the next spool poll. Socket-output errors propagate;
queued bytes alone never count as completed delivery. PicoOS does **not**
automatically resend an interrupted print job, which could duplicate pages.
Actual firmware tests against controlled PC endpoints now prove exact payloads,
reset failure, a stalled receiver timeout and successful subsequent transfer.
These tests send no printer-language data to a physical printer. See
`../proofs/NETWORK_RECOVERY_2026-11-17.md` for evidence and remaining limits.

Printer lists prefer the detected model (for example, Brother MFC-L3720CDW)
over an opaque advertised hostname. An explicit user alias takes priority over
both. Details retain the advertised identity and IP address to distinguish
identical models; profile IDs and connection settings are not renamed.

The resident printer pages track repaint damage: selection changes repaint the
old/new rows, language/paper/default changes repaint their value area, and
status changes repaint only the status strip. Page changes and a refreshed
catalog restore the complete page. The language selector offers only languages
recorded as supported, plus Auto. IPP document formats describe the IPP service;
they do not establish that every format works over the separate raw TCP port.

The device and Windows scanners also perform an optional read-only SNMPv1/public walk of
Printer-MIB interpreter families (UDP161). It supplements each discovered
candidate with explicit PostScript/PDF1.4-or-later/PCL5e/text evidence. It does
not equate generic PCL or PCLXL with PCL5e. Device queries reuse the finished HTTP
scratch buffer; both implementations accept only the target address/port, validate BER/request IDs
and increasing OIDs, and stop after 16 entries, six seconds, or
a one-second missing reply. No SET operations exist. SNMP being disabled or
unavailable does not discard an otherwise valid discovered printer. The
device scans also stop promptly on cancellation. Current
Auto preference is unchanged; absence of a language from this optional table
does not negate evidence from other probes in the same scan. Windows sockets
bind to an active Wi-Fi interface and accept only the connected printer peer.

PicoOS owns printer discovery, profiles, capabilities, job conversion, Wi-Fi,
IPP and raw TCP transports, cancellation, and cleanup. Applications describe pages
through a semantic document service; they do not open printer sockets, choose a
printer language, parse IPP, or receive network credentials.

Printing is Wi-Fi-only. The W5500 accessory and ABI 0.12 diagnostic TCP stream
are not printer transports and must not be used as an automatic fallback.

PDF, PostScript, PCL5e and plain text use the raw TCP service on port 9100.
PWG Raster uses the saved IPP queue and port.

## Implemented foundation

- ABI 0.13 appends `CalcDocumentApi`. One foreground app can stream a PDF to a
  private SD path, draw integer-point rectangles, lines, and UTF-8 text, finish
  pages, finish the document, or cancel it. Returning or faulting removes an
  abandoned partial file.
- ABI 0.14 appends `CalcPrintApi`. One foreground app can describe a document
  for the saved default printer, submit it, poll connection/send progress,
  cancel it, and release the terminal handle. The app never selects a language,
  address, or transport.
- The PDF 1.4 writer retains only 32 page/object offsets and a small formatting
  buffer. Neither the complete file nor a rendered page lives in RAM.
- Text uses PicoOS's actual 5×7 glyph catalog as vector rectangles. Lowercase,
  GD&T, metrology, Greek, mathematics, and technical symbols therefore work
  without an embedded third-party font or printer font assumptions.
- `PDF Maker` is the simulator/RP2350 reference app. It creates
  `reports/picoos-sample.pdf` through the public ABI or sends the same semantic
  report to the saved default printer. Its print route displays connecting/send
  state and exact byte progress; Escape requests cancellation and F10 still
  follows resident foreground-exit cleanup.
- The fixed 4 KiB `PPRF` catalog stores up to eight CRC-protected profiles.
  Automatic rediscovery refreshes host/model/capability facts while preserving
  explicit user overrides for the display name, language, and paper.
- The OS-owned profile manager atomically loads and replaces that catalog,
  commits mutations only after durable storage succeeds, distinguishes a
  missing catalog from corruption or I/O failure, and requires an explicit
  reset before overwriting corrupt data. The simulator store persists it as
  `printers.pprf`, outside every application's private directory.
- The allocation-free printer-settings controller exposes Scan, saved-profile
  details, default selection, supported-language/paper cycling, confirmed
  removal, and explicit corrupt-catalog reset. Backspace is ignored on these
  non-text screens; Escape navigates back. The Windows Settings screen uses it
  now. The device Settings screen also renders it and persists the same PPRF
  catalog at `/picoos/printers.pprf`. The resident device Scan route is wired to
  the gated CYW43 backend; while the activation lock is closed it still reports
  that discovery is not enabled and advertises no print capability.
- The selected automatic language order is direct PDF, PostScript, PCL5e, then
  plain text. A common semantic renderer selects one of the four before drawing,
  so output is generated once in the language advertised by the stored profile.
- A reusable fixed-memory discovery inventory merges IPv4 service observations.
  The printer probe plan is deliberately bounded to raw 9100, IPP, HTTP/HTTPS
  management, and SNMP. This same inventory is the foundation for a future
  general Network Scanner app.
- A fixed-capacity, compression-safe mDNS decoder retains only bounded A, PTR,
  SRV, and TXT records and rejects malformed/truncated packets. The printer
  correlator follows DNS-SD service instances to IPv4 hosts, deduplicates
  IPP/IPPS aliases by advertised UUID or hostname, and recognizes exact PDL MIME
  values without confusing PCL XL with PCL5e.
- A bounded IPP/2.0 Get-Printer-Attributes codec infers printer name/model,
  PDF/PostScript/PCL5e/plain-text support, Letter/Legal/A4, color, duplex, and
  resolution. It never sends a print operation.
- The Windows scanner uses active Wi-Fi interfaces only. It asks for
  `_pdl-datastream`, `_ipp`, `_ipps`, and `_canon-chmp` and follows returned
  instances and hosts. Raw and IPP eligibility are evaluated independently.
  A real scan on 2026-11-06 received the user's printer advertisements, queried
  its IPP capabilities, confirmed port 9100, and durably saved one default
  profile in about 2.5 seconds.
- The production device scanner now follows the same evidence policy through
  raw lwIP: join the mDNS multicast group, collect bounded PTR/SRV/TXT/A facts,
  live-probe port 9100, query the IPP endpoint and merge discovered profiles.
  A sole printable result may become the default. It feeds the watchdog during bounded
  waits, uses static resident packet workspaces rather than shell stack, and
  performs no subnet sweep. Initial questions request unicast replies (RFC 6762
  section 5.4); one multicast retry after one second retains multicast reception
  and bounded cancellation-aware waits. Two-printer discovery now passes on the
  standard Pico 2 W/PicoCalc; persistence/failure/coexistence checks remain open.
- The print spool pump uses a 2 KiB buffer, supports short writes and temporary
  backpressure, reports byte progress, and never loads the whole job into RAM.
- The resident service binds the profile manager, automatic semantic renderer,
  OS-owned staging file, spool pump, and raw-TCP backend. App exit reclaims an
  unfinished document/job. The Windows backend bounds each socket write to the
  underlying 1 KiB stream limit even though the spool buffer is 2 KiB.
- The device backend stages `/picoos/active-print-job.tmp` on SD, enables only
  bounded raw lwIP TCP resources, writes at most 1 KiB per socket operation,
  and waits until all queued bytes are acknowledged before closing and deleting
  the stage. Wi-Fi readiness comes from the resident connection owner; W5500 is
  never consulted. The service pointer and capability remain locked off.
- The Windows integration test renders a semantic report using automatic
  profile selection, streams it through the bounded spool pump and real
  nonblocking TCP socket, and proves that a loopback raw-print endpoint receives
  identical bytes. Its ephemeral test port is not a change to the product's
  fixed port-9100 rule.
- The PostScript Level 2 renderer implements the same bounded page, shape,
  color, UTF-8, and PicoOS-vector-glyph model as PDF and is byte-fixture tested.
- The monochrome PCL5e renderer maps the common 1/72-inch coordinates to PCL
  decipoints, emits clipped black/white rectangular rules, approximates bounded
  diagonal lines, and draws every PicoOS glyph from the shared bitmap. It uses
  Letter, Legal, and A4 page commands from the
  [HP PCL 5 technical reference](https://www.hp.com/ctg/Manual/bpl13210.pdf)
  rather than depending on printer-resident fonts.
- The plain-text fallback retains one 80-column page in a fixed 6,720-byte
  buffer, orders text by page position, ignores graphics, and replaces
  non-ASCII characters with `?`. That loss is deliberate and documented; it is
  selected only for profiles with no supported page-description language.

The profile, renderer, spool, and host raw-TCP path are wrapped in a resident
public simulator print-job service and tested through a real loopback socket.
The separate lab
UF2 has now proved CYW43 association and all four renderer routes against one
physical printer, plus exact 4/256/16 KiB transfer and reconnect integrity; see
`proofs/PRINTING_HARDWARE_2026-11-06.md`. No production device firmware build
advertises printing or activates its newly integrated scanner/transport yet.

## Printer profile policy

Profiles are OS-owned and eventually live under `/picoos`, not inside any app's
private directory. A profile records a stable discovery identity, current host,
display/model names, port 9100, language and paper masks, color/duplex facts,
preferred resolution, discovery evidence, and last-seen time. Unknown facts
remain automatic; users should not have to transcribe a printer's technical
settings.

Discovery starts from a printer-service announcement. IPP and optional read-only SNMP
queries can then refine language, model, paper, duplex, and color support. A
profile remains usable while a printer is offline; rediscovery updates it when
the printer returns.

## Rendering route

Applications use the same page commands regardless of destination. For a saved
file, PicoOS selects the PDF renderer. For an ABI 0.14 print request it selects
from the stored profile:

1. direct PDF when the printer accepts PDF on port 9100;
2. streamed PostScript when advertised;
3. PWG Raster over IPP;
4. bounded monochrome PCL5e rule/vector-glyph output;
5. plain text for text-only reports.

This avoids converting an already-written PDF on the RP2350. The target format
is chosen before drawing, and output is generated once as the app submits page
commands. If an app needs both a saved PDF and a printed copy, the eventual OS
service may tee compatible output or replay a bounded document source; the app
still does not handle printer languages.

## Remaining implementation gates

The first integrated PicoCalc printer scan on 2026-11-16 panicked with
`sys_timeout: timeout != NULL, pool MEMP_SYS_TIMEOUT is empty` and rebooted
into safe mode with a resident fault. The shared lwIP options used the default
core-only timer count despite running SNTP. The pinned upstream SNTP source
requires one additional timer; without it, SNTP can occupy the reservation for
TCP's lazily started timer. The options now reserve the core count plus one,
and NetworkTime compile-checks that requirement. No SDK source, dependency,
watchdog policy or application ABI changes. Rebuild and physical retest results
are recorded in `../proofs/PRINTING_PICOCALC_2026-11-16.md`; the failed scan is
not printer discovery acceptance.

The integrated route can now be enabled in a separate, exact-app validation
build using `scripts/stage2-kit.ps1 -Feature printing`; no manual source edit is
needed. Follow `FEATURE_VALIDATION.md` after core and recovery tests. This is
a test candidate only; ordinary firmware's print gate stays locked.

1. Physically validate the gated production scanner, atomic profile
   persistence, SD spool file, acknowledgement drain, cancellation, network
   loss, large jobs, reconnect, and sleep/wake behavior before changing the
   activation constant or advertising `CALC_CAPABILITY_PRINT`.
2. The bounded interpreter-family SNMP supplement now passes on the actual
   PicoCalc and Windows scanner. The Brother
   exposes BR-Script3 through Printer-MIB while omitting PostScript from IPP;
   IPP alone is not sufficient for its full language selection. PJL remains
   optional/unimplemented, and raw-format confidence still needs testing.
3. Validate representative PDF/PostScript/PCL printers. The current physical
   evidence covers one printer through the lab firmware, not this integrated
   production service.

The loose-board lab test proves one printer accepts all four generated formats:
PDF and PostScript retained color, the intentionally monochrome PCL5e route
rendered solid black, and plain text remained plain text. It does not satisfy
the remaining device-service, discovery, resilience, or integrated
PicoCalc gates.

# Integrated printer visual failure — 2026-11-17

The user confirms model-first printer labels and the Brother default star look
correct. The existing overnight physical test output fails. They found ten
sheets and believe the tray was empty beforehand: first "Unsupported PDF data:
1177", second PDF rectangle commands, then eight blank pages.

Reported commands: "2 2 re", "224 648 2 2 re", "216 646 2 2 re",
"222 646 42 re", "216 644 2 2 re", "220 644 2 2 re", "224".
Preserve the transcription; do not assume spacing or page attribution is exact.

No new print job was submitted during this investigation. Production printing
remains locked; hold the planned PDF Maker Print-button test. This overrides
any interpretation of earlier transport PASS as physical page acceptance.

Host reconstruction runs the actual run_print_validation and resident Service
against the existing host test backend. Its staged and sent bytes match, size
16,644, SHA256 1B462EB57FB143CD860D67337D1ED19DCB11A63D066143D422331B2C97F61ADF.
Poppler pdfinfo accepts one Letter page, PDF 1.4, no encryption. pdftoppm renders
the expected blue header, metrology symbols and report cleanly. The reported
"224 648 2 2 re" occurs at byte 8332 in this reference.

Artifacts: build/print-reference.cpp and .exe, integrated-print-reference.pdf
and .png. This is a host reconstruction, NOT a capture of the bytes received
by the printer. Existing native PDF Maker output is a different document.
No source implementation or firmware changed during this initial inspection.

Brother lists PDF 1.7 and BR-Script3 emulations for this model:
https://www.brother-usa.com/p/laser-printers/MFCL3720CDW
The located general Brother PDF error FAQ does not identify code 1177; do not
invent its meaning or assume the model lacks PDF support.

Next print investigation: capture the integrated rendered job to a controlled
PC endpoint, compare against the exact reference and validate PDF framing and
completeness before another physical page. Distinguish byte-stream corruption,
job framing/language selection and printer PDF interpretation. No automatic
fallback/retry of a possibly delivered physical job. Meanwhile, independent
Shared file-picker acceptance can proceed with the user.

## Actual integrated print capture

Added restricted PRINT_CAPTURE: use the real print service, renderer, SD stage,
network worker and TCP backend, but substitute only the destination socket with
an explicitly configured private PC address on fixed port19104. Catalog/model/
language stay unchanged, and normal callbacks are restored on all returns.
No bytes are forwarded to a physical printer. New bounded PC listener script
preserves captured bytes and SHA256; protocol test passes (110 total host tests).

On combined UF2 BC64555B3305CA21A129A2DB0BEA8E035771084826E3E451FFB93FD066A4F764,
the actual Calc sends 16,644 bytes, captured as build/picocalc-print-captured-1.pdf.
SHA256 exactly matches the host reference above. Poppler accepts one Letter
page and visually renders the intended report. Logs: print-capture-device-1.log,
print-capture-listener-1.log, print-capture-startup.log. This validates this
current integrated byte path; it cannot retroactively capture the failed job
or establish why the Brother rejected it. PDF physical acceptance remains FAIL.

Also found that the former zero-byte PRINT_CANCEL diagnostic opened a socket
to the physical default before cancelling. Zero payload did NOT establish zero
printer side effects. It could explain blank sheets, but their cause is not
proven. Corrected PRINT_CANCEL always uses the private PC endpoint/port19104,
refusing missing configuration, with normal callbacks restored afterward.
Final combined UF2:
277E902F6878BD7971A016974F003927264619282066F55BC9FA9C54FB782F61.
BIN1,045,576 / initial libc headroom50,440; clean boot/all devices ready/fault0.
Corrected cancellation passes with0 bytes in print-cancel-pc-only.log. Catalog
hash remains 63eadc18...cc773cc. No new physical print submitted in this session.

The proposed PostScript comparison cannot proceed through this saved profile:
the user sees only PDF and AUTO:PDF. A read-only IPP Get-Printer-Attributes
query to 192.168.2.54:631/ipp/print confirms model "Brother MFC-L3720CDW series"
and document-format-supported: application/octet-stream, image/urf, image/jpeg,
image/pwg-raster, application/pdf. Neither PostScript nor PCL is advertised
there. Artifacts: build/brother-capabilities-request.ipp and
build/brother-capabilities-response.ipp. The selector matches current evidence;
do not force a format based only on a model marketing page. IPP support also
does not prove raw-port support. PDF error 1177 remains unexplained, and no
further physical job is authorized by this diagnosis.

The user also reports printer-details flicker. The resident renderer previously
cleared the entire display on every selection/value change. It now retains a
small damage snapshot: old/new selection rows, changed detail values and status
strip only; complete frames on page/profile/storage-state transitions, catalog
list changes and explicit invalidation. Host regression covers these cases.
All 111 host tests pass (build/printer-view-host.log). Combined firmware passes
stack/flash/headroom gates: BIN 1,048,776 (+3,200), libc headroom50,348 (-92).
Deployed SHA256 4E127ABDD5F682E751189212F18DD29ABBE6D9E8B73A46B7DE6B6F786AC2054E
after verified RP2350 BOOTSEL. Startup reports all devices ready, fault0 and
safe_mode=no (build/printer-view-startup.log). User confirms flicker is FIXED.
All seven standard build modes and ZIP manifests pass the refresh.

Cancellation capture limitation: the PC listener timed out without accepting
a connection (60s); there is no captured zero-byte file. The device's zero-byte
cancellation status is the available evidence, and routing to the PC rather
than the physical printer is established by the diagnostic implementation.

## Read-only interpreter inventory

A bounded SNMPv1/public GETNEXT walk of Printer-MIB interpreter columns 2,3,5
on 192.168.2.54:161 returned family/description pairs: 3/PCL, 6/BR-Script 3,
47/PCLXL, 1/XL2HB, 37/AUTO. Level strings are all "0.73" and do not establish
a particular PCL dialect. This is direct printer evidence for PostScript,
separate from its narrower IPP document-format-supported response. No SET,
print job or configuration change was sent. Raw packets are saved under
build/printer-snmp-response-*.bin; probe source is build/printer-snmp-readonly.ps1.
The helper wrote Console output directly to tool output rather than its log;
the binary responses are the durable raw evidence.
MIB definition: https://www.rfc-editor.org/info/rfc3805/ .
Family numbers: https://www.iana.org/assignments/ianaprinter-mib/ianaprinter-mib .

Implemented an optional bounded read-only interpreter-family walk in resident
discovery: reuse finished HTTP scratch, validate BER/IDs/OIDs, source-address
and port filter, at most 16 entries/6 seconds, one-second response timeout,
cancel promptly and detach/free UDP before scratch or callback context expires.
Add only explicit supported families; generic PCL/PCLXL do not imply PCL5e.
Missing/disabled SNMP leaves existing discovery usable. Auto order remains
unchanged, and absence from this table does not remove previously advertised PDF.

112 host tests pass, including the real Brother response, all truncations,
wrong IDs/types/community/version, repeated/backward/out-of-subtree OIDs, BER
length bounds, oversize packets, printer errors and conservative language mapping.
Combined image passes gates: BIN1,051,600, libc headroom50,348. SHA256:
8180D0CBF07277AAA2F3719CC0A242B73BC7D32625C038CDEE3C257E94BE6791.
Loaded through verified RP2350 BOOTSEL; clean startup/all devices ready, no fault
or safe mode (build/printer-snmp-device.log). Requested a user-driven discovery
rescan. First scan sees only HP192.168.2.29 (SNMP adds no languages); the Brother
was absent from this mDNS result. Existing profiles are retained. Brother
interpreter discovery acceptance remains pending, not a failure of the codec.

Subsequent user scans reach both printers: Brother192.168.2.54 reports
interpreter language bits0x2 (PostScript) on two scans, and both finish with
saved=2/raw_fail=0/ipp_fail=0. User confirms POSTSCRIPT appears, with no restart
or flicker. They deleted/re-added the profile before it appeared and asked not
to spend time fixing saved-profile refresh. Record that observation without
claiming a proven merge bug: the first scan saw only HP, while the current
merge implementation replaces capability facts when that printer is observed.
No refresh behavior changed. Runtime free margins after scans: shell7,952,
scheduler heap15,688/min15,688, network worker5,120, keyboard2,736 minimum,
maintenance2,776 minimum. No reset/fault occurred.

Windows now uses the same bounded codec and Wi-Fi-bound UDP query. All112 host
tests pass again. A real CLI scan into isolated build/snmp-scanner-live-test
stores Brother languages0x3 (PDF+PS); HP's raw-port probe fails on that run and
is not saved in that isolated test. No existing user profiles modified.
Log: build/snmp-scanner-live-test.log. All seven standard firmware modes and
ZIP manifests pass (build/printer-snmp-*.log); portable Windows bundle refreshed
(22 apps, SHA256 1f89cb506a3cff333730e861e37a7a9cbb252c720020ec513d9877264da17835).
No new dependencies or ABI/file-format changes.

## PostScript capture before paper test

USB download of the real catalog confirms Brother is default (index1),
preferred_language=2 (PS), languages=3 and evidence=23. Catalog SHA256:
c332be08741ecbccf31f7519b719f3b003b510b0b95ee95497e00c22a27b9d16.
PRINT_CAPTURE sends 22,718 bytes to PC19104, not the printer. Captured PS and
an independent host run of the actual diagnostic/renderer match exactly:
57B02554E8BDA0906EA7B684C665BC1B9BD0CEB4BFF0FB4C6DCD8FE48A39F6BA.
Header is %!PS-Adobe-3.0; one showpage and %%Pages:1/%%EOF trailer. No PostScript
interpreter is installed here, so this is byte/framing inspection, not a claim
of Ghostscript rendering or physical printer success.
Artifacts: picocalc-postscript-captured-1.ps, integrated-postscript-reference.ps,
postscript-capture-device-1.log, postscript-capture-listener-1.log under build/.
Asked user to clear old sheets and confirm readiness before ONE supervised
PostScript test page. No new physical page has yet been sent. PDF error1177
remains open regardless of this PostScript result.

## First supervised physical PostScript job

User confirmed the output tray was ready. Sent exactly one PRINT diagnostic on
the existing combined firmware, with Brother default and PostScript selected.
USB reports Wi-Fi up, bytes_sent=bytes_total=22,718, completed/result0, then
normal diagnostic return. Log: build/postscript-physical-device-1.log.
This is acknowledged transport success only. Asked the user to verify one
sheet, blue header/white title, readable text and the diameter/plus-minus/
position symbols, with no errors or extra sheets. Physical page acceptance is
pending their reply. No automatic resend; PDF1177 remains open.

User inspection: "Looks identical to the image I saw you inspect earlier."
Accept PostScript diagnostic appearance on actual Brother hardware. No errors
or extra sheets reported; the page count was not separately stated. This closes
the visual appearance check for this PostScript diagnostic only, not PDF1177
or all printers/formats. Next, user was asked to invoke PDF Maker's actual
PRINT SAMPLE REPORT button once and check completion, responsiveness, screen
flicker and exactly one new correct report sheet, leaving the app open.
Capture: build/pdf-maker-human-print-1.log (240s COM11).

User's app result: "It did print correctly." They report severe continual
flicker on progress and full-screen flicker on the main two-button page.
Record actual native Print-button/report-output PASS via PostScript, with UI
flicker a known fixture limitation. The user clarified the narrow fixed-report
app is for testing and not worth UI polish. Briefly started repaint edits were
reverted before building/deploying; no app or firmware changed in this step.
User exited with F10 and reports launcher/both cables connected. The serial
capture confirms launch but expired before that exit; no captured return claim.
README now explains test-only purpose and warns against copying its redraw loop
into real apps. PDF1177 remains independently unresolved.

## Minimal PDF compatibility probe (PC to Brother)

Testing resumed at the user's request. COM11 USB responds and saved printer
catalog remains c332be08...27b9d16 (Brother default/PostScript); no settings or
firmware changed. Prepared a conventional 719-byte, one-page PDF1.4 with direct
stream Length, standard Helvetica text and one blue rectangle. Title:
"PicoOS minimal PDF test". Hash:
8FF9B60DC7D16D52456DBCD11C57851FF1F85A97C03236D1E50DC6E5F0B398B6.
Poppler pdfinfo accepts it and rendered PNG was visually inspected. Poppler
reports local missing Symbol/ArialUnicode font warnings; the used Helvetica
text renders correctly. This probe changes several document features versus
the original, so a success alone will not identify a specific PDF defect.

Sent exactly once from PC to Brother192.168.2.54:9100 with a bounded connection/
write and send shutdown. Single-attempt script refuses an existing log and
verifies the exact file hash. PC write returned for719 bytes; that is not a
device-side acknowledgement or paper acceptance claim. Asked user for printed
content/count/error. Files: build/minimal-pdf-probe.pdf/.png,
send-minimal-pdf-once.ps1 and minimal-pdf-physical-send.log. Await reply; no retry.

Prepared (NOT SENT) a single-variable follow-up using the exact original Calc
capture: replace `/Length 5 0 R` with `/Length 16158` (same byte length), leaving
all content, object order, xref offsets and trailer intact. The now-unused
length object remains legal. File build/picocalc-pdf-direct-length.pdf passes
pdfinfo and renders locally. This is an isolated diagnostic artifact, not an
OS writer change or evidence that indirect Length caused error1177.

Minimal probe physical PASS: user confirms a single correct sheet matching the
inspected image. The Brother accepts at least this conventional PDF over9100.
Before changing document features, sent ONE unchanged original Calc-captured
16,644-byte PDF from the PC to the same endpoint (hash1B462EB5...7F61ADF).
This controls for document content when comparing the original failed delivery
and a current PC delivery. Script build/send-original-pdf-once.ps1 verifies hash
and refuses a second attempt; log build/original-pdf-pc-send.log records write
return/send shutdown. Await user's page count/content/error report. The
direct-Length variant is still NOT SENT; no OS/source changes or new inference
of root cause. Local raster comparison of original/direct-Length variants is
pixel-identical (PNG SHA2569FCF959F...381CA43E).

Original unchanged PDF from PC physical PASS: user reports "Single page.
Correctly printed." The document itself is accepted by this printer in this
current delivery; no need to change its indirect Length based on speculation.
This does not explain the historical failed delivery or prove a Calc-side bug.
No direct-Length variant was sent. After the real print workload, FILES and
local PDF diagnostics both return app=0 on the Calc (after-physical-print-files.log
and after-physical-print-pdf.log). Asked user to select PDF instead of PS on the
saved Brother profile, return to launcher and confirm before one diagnostic
print from current firmware. No automatic resend on failure.

User selected PDF and confirmed readiness. Downloaded catalog verifies Brother
default192.168.2.54 and preferred_language=1; hash
e83d98a2b2bc0a4bdef0e040bfcd1f23331553b25e41d10f7be62a8d36fd961c.
Sent ONE PRINT diagnostic from unchanged combined8180D0CB...94BE6791 firmware.
Wi-Fi up, bytes_sent=bytes_total=16,644, completed/result0, normal return.
Log: build/pdf-physical-current-firmware-1.log. Asked user for actual paper/count/
errors; awaiting reply. No PDF writer, transport or firmware changes during
this controlled comparison and no automatic retry.

Current Calc physical PDF PASS: user replies "Hey! That worked." No writer,
transport or firmware changed during this comparison. The original1177 remains
unexplained and no longer reproduces in this controlled attempt; do not label
it a repaired defect. No direct-Length variant was sent. No more paper needed
for this comparison. User requests outlined headers instead of large blue fills
for future test pages to conserve toner. This requirement is recorded; the
unused test templates have not yet been changed or rebuilt.

Post-print health capture build/post-print-health-20261117.log: shell stack
free5,800, network worker5,120, scheduler heap free/min15,688. FILES and local
PDF diagnostics also returned app=0. Brother remains explicit PDF/default.
Next testing moves to live SMB; see SMB_PICOCALC_2026-11-17.md.

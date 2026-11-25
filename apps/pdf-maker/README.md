# PDF Maker

PDF Maker is a document- and print-service testing fixture. Its fixed report
demonstrates service calls for future PicoOS applications; inclusion in current
validation/showcase packages does not make it an intended everyday PDF tool.
It creates `reports/picoos-sample.pdf` in its
private app directory, or sends the same semantic report to the saved default
printer, without holding the document or a rendered page in RAM. Printing shows
connection/transfer progress; Escape cancels the active job.

Hardware status (2026-11-17): the user confirms the native Print button produces
the correct report through the Brother's PostScript interpreter. Main-page and
progress-page full redraws cause severe visible flicker. The user explicitly
does not want UI-polish work spent on this narrow testing fixture, so that work
is deferred. Do not copy its repaint loop into real apps: follow
`docs/UI_CONTROLS.md` for incremental drawing. The resident PDF/printing services
remain intended for real apps. The separate PDF-over-9100 error1177 remains open.

The report deliberately includes lowercase text, GD&T, metrology, Greek, and
mathematical symbols. The OS renders them from the same 5×7 glyph catalog used
on screen, so PDF output does not depend on an installed host or printer font.

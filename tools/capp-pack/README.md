# `capp-pack`

Host-native utility for inspecting and strictly validating version 0 `.capp`
application packages.

Implemented commands:

```powershell
capp-pack version
capp-pack inspect <application.capp>
capp-pack validate <application.capp>
capp-pack fixture <output.capp>
```

`fixture` creates the deterministic native loader conformance package staged at
`sdcard/apps/loader-check.capp`. General manifest/ELF packaging and PNG icon
conversion remain to be implemented.

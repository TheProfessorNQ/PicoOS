# Shared picker physical acceptance — 2026-11-17

Standard Pico 2 W in PicoCalc, stock keyboard firmware, original SanDisk32GB
SD, both USB cables connected, batteries out. Corrected file-exchange UF2:
789B021806D5D35C1D3B5FC32C631AA111488DC20C64CFA29D256D244D6ABE48.

Initial failure: selecting Shared returned INVALID_ARGUMENT (app=-1), without
a device reset. Root enumeration incorrectly used the nonempty file-path
validator. The provider now permits its fixed root for listing/stat only;
root mutations/opens and traversal remain rejected. All 110 host tests pass,
including actual-provider/FolderPicker regression. Selection redraw is limited
to old/new rows in the resident location/export/import pickers.

The user confirms Shared now opens, Up/Down is free of full-screen flicker, and
Backspace leaves the picker open. They navigated into usb-transfer-test,
exported a file, then selected and imported it through the OS picker. The app
returned to Diagnostics. Its result screen is too brief for comfortable visual
inspection; USB confirms `stage2 returned status=0 app=0`.

Export: /shared/usb-transfer-test/picoos-export-29227503.bin
Import: /data/9ba3915b16a948ea89efb96e605d1603/conformance/import-29227503/picoos-export-29227503.bin
Both are 16 bytes, SHA256:
8731ef43f5d16eb9d6dbb4a84e6adc8c8cd9db1264d3cc6b08971457bd633bd1.
Independent USB download contains exactly `PicOS export OK` plus newline.
PC copy: build/shared-picker-human-export.bin. Log:
build/shared-picker-transfer-ui.log.

Measured free margins after this workload: shell stack5952, scheduler heap15688
current/min, network-worker stack4440, keyboard2744, maintenance2792 bytes.
The max_key_dispatch_us counter includes the blocking native app's entire
96.8-second invocation; it is not evidence of a 96.8-second key response delay.

This closes the basic Shared human workflow, not the full large/unusual-file,
SMB authentication/reconnect/multi-profile, power-loss or media-failure matrix.
Production file-exchange gates remain locked. Completed files are retained.

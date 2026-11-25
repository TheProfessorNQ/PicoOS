# SSH saved-settings recovery — 2026-11-23

User observed “Trust store unreadable; check private SD data” and no saved Pi
profile. Captured actual screen: build/ssh-trust-error-20261123.png.
Read-only USB backup build/ssh-settings-before-recovery-20261123.bin is1133B,
schema3, valid outer PSET CRC; SHA256
9eaa2d936431258c4beaf2f27f14da123711f5ab22fbe90319fb60426a71e738.
No credentials were printed or decrypted. CRC validity does not prove encrypted
authentication; current app rejects schema3 before attempting decryption.
The hostname update intentionally requires schema4, documented in HOSTNAME_LOOKUP.
This explains the rejection without establishing any SD hardware fault.

SSH0.3.3 provides a dedicated recovery page: distinguish format mismatch,
integrity failure and SD service failure. All connection shortcuts remain blocked.
Archive settings and start fresh requires two activations, with Escape cancelling
the confirmation. Reset renames the intact original to the first unused private
ssh-settings.saved-N.bin (0..9), never overwrites an archive, and does not reinterpret
or implicitly trust old host keys. Failed rename/full slots keep the app blocked;
SD service failures disable reset. Successful archival restores a blank editor;
future connection still requires independent host-key verification.

Verification: actual-app --storage-check passes incompatible file, first-press
nonmutation, cancel, exact archive preservation, fresh reopen, rename failure,
full backups and SD-error cases with no TCP opens or settings replacements.
Registered as calc_ssh_storage_recovery_tests. Existing local SSH baseline passes
login, saved-password behavior, authenticated-vault tamper and changed-key refusal.
Standard native package validation and stack check pass:315432B, stack entry15400
+ helper4168 + headroom8192 <=28672. Package SHA256
c59ad0f826b116b07ddf33a8aaac5c9e0d4d66edaa680f0de55a948ea6682bc3.
Old package backed up read-only before transfer. New app uploaded and hash-verified.
No Pico/controller build or flash. No settings were reset by the agent.

Physical recovery acceptance pending; do not call the user's profile restored.

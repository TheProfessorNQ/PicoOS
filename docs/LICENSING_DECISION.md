# PicoOS Licensing Decision

2026-11-26 — The owner authorized public distribution of the stock-derived keyboard controller, its corresponding source and build files. The controller archive includes GPLv3, third-party sources and their notices. This exception applies to the controller distribution. PicoOS and app source remain in the private repository.

The source repository remains private. On 2026-11-26 the owner authorized a separate public repository for compiled PicoOS firmware and apps. Release artifacts include the third-party notices for the standard Pico 2 W distribution. No first-party open-source license has been selected.

PicoOS has so far been implemented independently. Picoware was studied only as
a comparison and no Picoware source was imported. That separation matters:
Picoware is GPL-3.0, so copying or adapting its implementation would require a
compatible GPL distribution strategy and explicit notices/source obligations.

If the user later chooses to publish PicoOS to the wider PicoCalc community,
distribution terms can be selected at that time. Publishing it at no charge and
granting permission to copy or modify it are separate choices, so that future
decision should be explicit. It is not a current milestone or blocker.

For future reference only, common choices include:

| Choice | Practical effect |
|---|---|
| Apache-2.0 | Permissive use with an explicit patent license and notice requirements. A strong default for an SDK/OS meant to invite third-party apps. |
| MIT | Very short permissive terms, but no express patent grant. |
| GPL-3.0 | Improvements to distributed PicoOS derivatives remain source-available under GPL terms; incorporating compatible GPL code becomes possible. |

The firmware/shell, SDK headers, host tools, and first-party examples can share
one license or be licensed separately, but a split increases contributor and
release bookkeeping. Application authors retain ownership of their apps unless
their own manifest/project says otherwise; using the ABI alone should not force
an app to adopt the shell's license.

PicoOS will continue to maintain the clean implementation boundary from GPL
Picoware code. No licensing work should be scheduled unless the user explicitly
changes the project from private use to public distribution.

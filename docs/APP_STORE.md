# PicoOS App Repo

## On the Calc

The App Repo is included in the [starter SD apps](DEVELOPER_HANDOFF.md) for the standard Pico 2 W. On an existing card, you can copy just `apps/app-store.capp` if the store is missing. Preview 12 downloads firmware through **F5 → System Update**. Install or update individual apps from the App Repo. For the one-time bootstrap upgrade from an earlier preview, see [Recovery and Update](RECOVERY_AND_UPDATE.md).

Open **App Repo** from the launcher with a working network route, a set clock and a writable SD card. F1 refreshes the catalog. F2 cycles through All, Updates and New. Highlight a title and press Enter for its installed version, offered version and size. Press Enter on that screen to install or update. Escape cancels a download or returns to the list. Exit to the launcher to use the installed app.

App Repo 0.2.0 fetches the live catalog once on entry and once on F1. There
is no saved catalog on the card. Downloads and refreshes share the verified
HTTPS connection while it is open. A stale connection gets one fresh attempt
before any reply has arrived. Incomplete downloads are discarded. Escape
cancels without retrying. Closing the app releases the connection.

Preview 31 retains local IDs and versions during the launcher's normal scan.
An unavailable or invalid inventory falls back to an SD audit. Installation
still checks the actual package and its destination on disk. USB log lines
starting with `repo ms` split app refresh into connection setup, fetch,
verification and installed-version lookup. The time to load the App Repo
executable is separate.

From Preview 4 on, a fresh store install takes its filename from the verified package title, for example `Calculator.capp` or `D&D Companion.capp`. If the filename is occupied, the new file gets an ID suffix. Unsupported filename characters become spaces, and an empty result uses `App`. Updates preserve the existing filename, including UUID names created by Preview 3. You can rename one of those on your SD card and future updates will follow it.

New everyday apps go into `/apps` and new diagnostics into `/apps/Diagnostics`. Identity comes from the package UUID. Updating preserves its existing folder, filename and private app data. A newer local version is labeled **Newer local**. A private development build carrying the same version as a published build counts as installed. Increment the version to deliver a changed binary through the store.

## Enroll a developer once

These commands run in **PowerShell 7 on Windows** from the private PicoOS source checkout. Follow [developer setup](../DEVELOPMENT.md) and run `./scripts/apps.ps1 build -Configuration Release -Slug app-store` to prepare the host validator and pinned toolchain. Keep the catalog checkout separate from the private source checkout.

1. On **Phil’s PC**, create his publisher key and write the public part to a file. Send the resulting `phil.pub` to the release owner.

   ```powershell
   ./scripts/store-publisher.ps1 -Action request -PublicKeyFile "$PWD/phil.pub"
   ```

2. On **the release owner’s PC**, authorize that public key and return `phil.cert` to Phil. Enrollment uses the existing PicoOS release signing identity. Keep the certificate for future publications.

   ```powershell
   ./scripts/store-publisher.ps1 -Action authorize -PublicKeyFile "$PWD/phil.pub" -CertificateFile "$PWD/phil.cert"
   ```

3. On **Phil’s PC**, keep the certificate somewhere outside the source tree. Clone the public binary repository, for example into the ignored build directory.

   ```powershell
   git clone https://github.com/TheProfessorNQ/PicoOS-Releases.git build/store-binaries
   ```

The publisher signing key lives in the developer’s Windows user key store. Both public-key files may be shared. The release owner has a separate key for signing OS firmware. Adding a contributor to the private source repository and granting write access to the public binary repository are separate GitHub settings.

## Publish an app or an update

Assign each new app a unique UUID in `app.toml`. Keep its UUID when updating it and increase its numeric `major.minor.patch` version. Build the standard Pico 2 W package. On your own publishing PC run the following with your slug and certificate path.

```powershell
./scripts/apps.ps1 build -Configuration Release -Slug my-app
./scripts/publish-store-app.ps1 -Package build/apps-pico2w/packages/my-app.capp -Certificate C:/PicoOS-Publisher/phil.cert -Checkout build/store-binaries -Push
```

**Publishers must pull the updated `scripts/store-catalog.py` before publishing.**
The tool writes `store/catalog.bin` with a 44-byte reference followed by
the exact catalog bytes. The digest covers those bytes. Include this file,
`store/catalog.ref`, the immutable catalog and any packages in the same
commit so both the installed app and its replacement can see the update.
If an older tool updated only the reference, run
`./.deps/python-build/python.exe scripts/store-catalog.py snapshot build/store-binaries`
on a current binary checkout and publish the regenerated combined file.

Use `-Diagnostic` when publishing a diagnostic. On the release owner’s current development PC the initial publisher certificate is in `build/store-seed/owner.cert`. Preserve a copy outside `build`. Only compiled packages, their signed descriptions and public enrollment certificates belong in the public feed.

Direct publishing requires write access to the public repository. For a pull request, start a branch from its current main in your fork, run the same command without `-Push`, commit the `store` directory and open a PR. If another publisher updates the catalog first, reapply the command on fresh main. The reference and immutable objects must reach GitHub together. On either Calc press F1 to fetch the published catalog. GitHub edge caching can briefly delay visibility.

## Limits and recovery

The first format allows 128 application IDs, eight enrolled publishers, a 32-byte display name and a 4 MiB package. The installer checks app compatibility, ID, version, publisher signature and package integrity. It stages the download on FAT32 and uses PicoOS’s journaled replacement. Leave space for the download and the replacement copy. The old version remains usable after a cancelled or rejected download. App updates take effect on the next launch, including apps with stale flash pins.

A coordinated OS release can include an app set. Ordinary firmware-only releases leave installed apps in place. The OS publisher compares this bundle to the current public store before publishing. A manually restored or previously downloaded firmware bundle can carry older bundled apps. Open App Repo → Updates afterward to bring them current.

## Acceptance

Host checks exercise the same HTTPS client against the public catalog, validate every seeded signature, and cover new installs, upgrades after moving an app, damaged packages, duplicate IDs and downgrade refusal. The standard-board on-device check is to install an absent app, run it, then update an older app in a custom folder and confirm its saved data and launcher location. Combine that with the existing firmware-preview acceptance session.

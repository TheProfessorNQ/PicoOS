# Suspend and resume contract — 2026-11-23

## Automatic standby

F5 opens two Settings pages. Up and Down cross the page boundary and wrap at either end. On the first page, highlight AUTO-STANDBY and type the inactivity interval in whole seconds. The first digit replaces the previous value. Backspace removes a digit. Enter or leaving the row applies the edit, and closing Settings saves it. Zero means never and is the default.

The launcher and foreground app service calls check the deadline at the same safe points as a short Power press. Key activity, including a physically held key, postpones standby. USB file-transfer maintenance defers entry. Returning from standby starts a fresh interval. The keyboard-backlight dimmer remains independent. The setting occupies bytes 316–319 of the existing 512-byte POS0 record, previously required to be zero.

## 2026-11-25 deeper battery standby candidate

Short-Power wake failed in the first candidate. The corrected sequence keeps clk_ref on LPOSC and the POWMAN clock gate enabled while clk_sys, running on ROSC, goes dormant. Its 100 ms alarm returns control to the outer loop so the Pico can poll the controller for a pending power-button event. The controller checks the PMU even while the keyboard matrix is parked. The RAM-only test in tests/device/dormant_wake runs the actual clock routine before starting USB and reports elapsed time, wake count and clock-source restoration. On the standard board the three slices took 336,866 µs including oscillator restarts.

The standard Pico 2 W and stock-derived controller build 53540112 retain the foreground app in SRAM. LCD-zero standby holds both speaker amplifiers disabled and skips matrix scans. The first scan after wake suppresses already-held keys until release. The controller continues servicing the PMU, RTC, power key, I2C and existing critical-battery protection. On wake it reads the current headphone jack state to restore the speakers.

After Ethernet, TCP, SMB, Bluetooth, Wi-Fi and maintenance quiesce, PicoOS releases the CYW43 driver's hardware resources and powers the chip down. The shared BTstack and lwIP context survives. A radio client can power it up again on demand. The heartbeat waits for an awake radio before writing its LED.

Register 0x12 returns the register number and one battery-only status byte. The controller samples both AXP2101 status registers together outside the I2C interrupt while dark. It requires a successful read, battery present, discharging and VBUS good clear. The Pico also checks its own USB VBUS through the CYW43 before wireless shutdown. When battery-only operation is confirmed it can disconnect the USB pull-up until wake. A host attached during this interval enumerates after wake.

With both cores synchronized, no DMA transfer, no pending scheduler work, no enabled PIO state machine or PWM slice, and the expected timer and clock configuration, timed DORMANT uses the always-on timer and LPOSC. The PLLs stop between power-key polls. The crystal and PLLs restart, both microsecond timers advance, crossed alarms fire, and deferred RTOS ticks run after the second core resumes. Other conditions use the existing standby and ordinary idle paths. The controller and Pico power rails stay on throughout. The RTC epoch and foreground file handles remain in place.

**Device acceptance.** Check the current firmware's battery-side standby current before installation when a meter is available. After installation, use one unsaved Notepad line for a battery-only short-Power sleep/wake, including a letter held across wake. Check caret/text, new typing, sound, USB enumeration and one on-demand network connection. Read the retained `dormant_slices` and `dormant_ms` counters after reconnecting. Compare battery-side current using the same board, accessories, jack state and power source. Firmware builds and modeled timekeeping establish no current reduction on their own.

## 2026-11-24 active TCP wake correction

Physical Ethernet sleep/wake on CDB2A0AA resumed lighting but then bus-faulted.
TcpRouter::suspend now clears its established-stream state before cancelling
the retained outer handle and retiring the backend. Reads/writes after wake
return CANCELLED even before a status poll, including when checked close needs
a retry. Ordinary peer-close buffered-data draining remains unchanged. No
automatic reconnect/replay; the app closes the cancelled handle and explicitly
opens another. Actual-router regression reproduced the bad read and passes for
both forced providers after correction. Physical Ethernet/Wi-Fi recheck passed:
user confirmed retained app and fresh numbered echoes, host verified separate
post-wake connections without replay, and serial confirmed no reset. See
../proofs/NETWORK_SLEEP_WAKE_2026-11-24.md.

## 2026-11-24 sleep indicators

The Pico heartbeat is foreground-owned: sleep masks its physical output and
wake restores the remembered heartbeat state. Explicit shutdown also clears it
after power commit, including when Pico USB keeps the processor powered.
Controller53540111 masks the separate active-low PC13 front power indicator
whenever LCD brightness is explicitly zero (the existing suspend signal) or
the controller is soft-off. Normal LCD brightness is at least16. Battery and
charging callbacks update the desired indicator state through the same mask;
they cannot periodically relight it while asleep. Wake restores the current
battery-indicator policy, rather than blindly forcing the LED on.

The PMU charging/critical-battery warning output and cutoff policy are unchanged.
The build compares the stock low_bat/start_chg/stop_chg bodies with upstream;
host tests compile the real battery handlers and exercise them during sleep.
No protocol, loader, wake source or power-domain change. Visual LED acceptance
and measured savings are separate; see ../proofs/STANDBY_2026-11-24.md.

## 2026-11-24 power-saving implementation

Installed standard-board status: Notepad state/caret/wake accepted by user;
USB reattachment fixed and hardware-SLEEP entry observed (45 slices/4487ms),
with normal light restoration and post-wake logging. The battery/current gate
remains open. See the proof below for exact firmware and remaining checks.

The user's nine-hour battery observation (72% to22%) reopens standby power
acceptance. The previous implementation preserved state but merely blanked
backlights; it did not establish low-power operation. Battery percentages are
not a measured current or reliable coulomb count.

The new standard-board candidate preserves the same foreground stack, heap,
open SD files, caret and display RAM, with these additional steps:

- Stop audio and neutralize HID output; wait for an active network worker to
  finish before closing its transport. A completed worker result remains owned
  by the paused app. USB file transfers defer suspend as before.
- Close TCP/SMB transports without automatic replay. Wi-Fi disconnects and
  disables its station; standby overrides retained demand and NTP deadlines.
  Bluetooth disconnects/cleans its profile and acknowledges radio-off.
- Retire W5500 sockets and stop its PHY, retaining the header lease and saved
  link mode. Wake restores that mode; DHCP starts a fresh lease acquisition.
- Send LCD Display Off/Sleep In; wake uses Sleep Out/Display On without reset,
  clear or repaint. Both light settings are restored independently.
- Join network maintenance and the keyboard worker before exclusive sleeping.
  Poll the controller's Power event between at-most100ms hardware SLEEP slices.
  Timer/watchdog and app-owned SPI/I2C/PIO/PWM clocks remain available. The
  USB controller/PHY clocks also remain available for cable insertion/reset
  detection even without a host; active USB sessions still prevent exclusive
  sleep. Last-cycle counters persist in RAM and repeat in launcher telemetry.
  With forced VBUS sensing, a logical USB connection can survive unplug; the
  active-host guard therefore requires connected and not bus-suspended. USB
  IRQ may wake a slice early and is left pending for normal handler service.
  Retained telemetry includes elapsed sleep time and all CPU admission blockers.
  The second core uses the existing persistent rendezvous. IRQ masks, sleep clocks
  and SysTick are restored, and elapsed RTOS ticks are caught up after release.
  The pinned SDK's post-ROM-reboot sleep workaround is linked in.
- Keep ordinary servicing when USB is connected, DMA is active, a service
  cannot quiesce, or the rendezvous fails. Never force sleep through an active
  transfer. Log successful sleep/fallback slice counts on resume.
- Controller53540110 replaces its interscan busy wait with WFI. It preserves
  SysTick, I2C listening, PMU events, RTC and the existing recovery loader.

This is SRAM-retaining hardware SLEEP, not DORMANT or power-domain shutdown.
Pico EN stays high, PLLs and mainboard/SD rails remain powered, and arbitrary
accessory outputs are not changed. The W5500 module's power LED/MAC may still
consume power. Controller STOP is not enabled because its current I2C wake path
does not support it. No new app ABI or dependency version is introduced.

Host checks and cross-builds establish sequencing, not board current, panel
RAM retention or real multicore wake. Installation and grouped hardware results
are recorded in [the standby proof](../proofs/STANDBY_2026-11-24.md). Acceptance
requires retained unsaved text/caret, no dark-time input replay, immediate
editing after wake, actual USB-disconnected sleep slices, working reconnection,
and a measured-current or comparable overnight battery check. Do not repeat
unrelated pin/defrag/application tests for this change.

The historical implementation record below remains evidence for the earlier
state-retention behavior; its lights-only description is superseded above.

User correction: the short physical Power press must suspend the current app
and return to it on the next short press. There is no confirmation prompt, app
exit, launcher return, loss of unsaved edits, or replacement of the current page.
This supersedes the short-press-to-shutdown-confirmation design described in
SHUTDOWN_SERVICE.md. Explicit Settings → Shut down remains a separate operation.

Status: implemented in controller5354010E and matching Pico candidate; seven
focused host tests and both cross-builds pass. Installed/readback-verified on
the standard PicoCalc:49424B/201831ms, BOOT acknowledged517ms, exact0E identity,
display/keyboard/SD ready, no fault/safe mode. Grouped unsaved-Notepad physical
suspend/wake check passed: user confirmed text/caret retention, lights and no
sleep-time typing replay. User observed a couple-second wake delay. Logs show
no bus failures; exact-PWM comparison wrongly rejected the controller's normal
KB32-step rounding and ran the3sec restore retry. Pico-only correction passes
actual-HAL tests for all256 request values and cross-build, and is installed.
User wake-and-immediate-typing recheck: "perfect!" Log confirms
foreground_suspend=resumed lights=ready, with9936 bus exchanges and zero errors.
The grouped foreground-retention and wake-delay acceptance checks are closed.
Controller0E itself is unchanged; low-power current/STOP claims remain excluded.
The existing controller soft-off sequence lowers Pico EN and therefore cannot
implement this contract: Pico SRAM and the foreground stack must remain powered.
Do not label graceful shutdown, RTC retention, or restart as suspend acceptance.

Implementation order:

1. Resolve the controller PMU debug-output hang independently; retain recovery.
2. Add an OS-owned foreground suspend point shared by app input/drawing/yield
   and resident UI. Park the foreground call stack at a safe service boundary;
   do not abruptly suspend an RTOS task while it owns a lock or buffer.
3. Preserve app memory, open document/file state, UI focus and display contents.
   Blank the two backlights without clearing the panel or lowering Pico EN.
   Keep watchdog, controller event polling and required maintenance alive.
4. Short Power events must be available independently of permission to cut
   power. While suspended, drain/discard new typing without filling the input
   queue and blocking Power detection. Resume must not replay sleep-time typing
   or leave held keys/repeat stuck. External HID outputs must release held keys.
5. Resume to the parked call, restoring lighting without repainting the page.
   Network peers can time out during sleep; preserve OS ownership and report
   ordinary connection errors rather than promising remote-session retention.
6. Only then investigate clock/radio/STOP savings compatible with SRAM retention,
   wake sources, in-flight peripheral work and RTOS timekeeping. The first
   state-preserving implementation must not claim measured low-power standby.

Focused acceptance: unsaved Notepad text/caret and a Calculator screen survive
one Power/sleep/Power cycle; no confirmation or launcher transition; no stale
typing/repeat; long press retains the existing emergency-off behavior. Verify
HID release and an active-service boundary separately when their paths change.
Do not restart the entire app acceptance suite for this power change.

Implementation details: `ForegroundSuspend` parks the foreground call stack;
keyboard polling continues in its existing worker, or synchronously if the
worker is unavailable. Power handling runs outside the I2C lock. Legacy PWM
register writes now accept explicit LCD zero only under the advertised suspend
capability. Wake restores configured brightness and restarts the idle timer.
An active USB file transfer/cleanup defers entry without losing the request.
USB and Bluetooth HID owners send neutral reports and retain their handles.
No app ABI change, framebuffer allocation, SD unmount, Pico EN change, or
controller STOP mode is involved. A failed light restore is retried for three
seconds and logged; it never discards the foreground app's memory.

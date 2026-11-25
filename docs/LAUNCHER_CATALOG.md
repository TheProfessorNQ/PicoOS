# Launcher catalog paging

The resident launcher keeps one visible page of app metadata/icons: six entries
in grid view or eight in list view. The app and folder summary buffers each
hold eight objects, shared with the existing saved-view and validation paths.
Eight small name/path keys select a page; the launcher does not allocate an icon
for every installed app or depend on PSRAM. This replaces the silent twelve-app
and twelve-folder discovery limits found during physical testing.

## Ordering and navigation

Folders are optional presentation. Packages directly in `/apps` appear on the
main screen. See `LAUNCHER_LAYOUT.md` for the user's chosen arrangement and
the restricted test firmware's path requirements.

Settings comes first at the SD root, followed by folders and then applications.
Names sort with ASCII case folding; the complete path breaks equal-name ties.
Invalid packages remain visible with their filename-derived label and warning
icon, and consume ordinary positions in the sorted catalog. They cannot hide a
later valid app merely by appearing earlier in FAT directory order.

Each next/previous page scans the directory and retains only the closest keys
after/before the current boundary. Search filters the entire directory before
paging, with the same ASCII-insensitive substring behavior as before. The
navigation model stores the total count and a loaded window; an unloaded index
maps to no entry, never a stale app. View changes and returning from a child
restore the global selected position, replaying bounded cursors when necessary.
Adjacent paging takes one directory scan; restoring a distant parent page can
take several. Watchdog progress callbacks run during scans and identity audits.

Page changes repaint the visible row/tile footprints and erase empty trailing
slots. The header stays intact. Grid/list layout changes may clear the listing
area. Movement within a page repaints only the old and new selection footprints.

Favorites and Recents still store at most eight IDs and resolve them across the
whole app tree. Their existing duplicate-ID checks remain mandatory. Restricted
USB tests inspect their exact package path directly rather than searching only
the currently loaded page; execution still requires the exact authorized seal.

App Storage resolves pinned application names across the same bounded whole
app tree when opening or refreshing the pin manager. Its compact29-entry cache
holds only IDs, names and discovery status; it does not retain29 icons or depend
on the current folder, search or visible page. Repainting/navigation uses this
cache without filesystem scans. Missing packages show APP NOT FOUND; duplicate
IDs and incomplete scans are explicit instead of selecting an arbitrary name.
This fixes the former OTHER APP fallback for valid pins outside the loaded page.
The name lookup does not change pin metadata, placement, or launch validation.

F4 changes only the favorite marker in All and Recent views. Removing an item
from Favorites repaints the changed list without clearing the header. History
records a user-opened app after the runner returns and restores the shell,
including an app-level cancellation or unavailable-feature result. Rejected
packages, launch gates, cleanup failures and automated USB test invocations do
not add history. Returning from an app launched in Recent refreshes the visible
order to match the saved most-recent-first IDs.

## Safety bounds and errors

This removes the twelve-item display limit, not every safety bound. A directory
scan examines at most512 filesystem entries and reports an incomplete catalog
if that bound, a path/name bound or an I/O error prevents a full scan. The existing
whole-tree identity audit remains limited to512 entries, eight nested levels,
128 distinct application IDs and32 duplicate IDs. An incomplete audit blocks
native launches and is visible in the footer. Expanding those bounds or replacing
the audit is a separate design task; do not silently bypass it for pagination.

Settings remains present at root even when the SD directory cannot be opened.
An incomplete page cannot authorize a cached app. USB file mutations return to
root and rescan; external card insertion/removal still requires power off.

Host regression coverage includes54 mixed entries, six/eight-row pages in both
directions, short final pages, aliasing cursor storage, invalid packages,
duplicate display names, searches beyond the old limit, row-to-summary mapping,
unreadable/mid-read-failure cases, scan ceilings, and no-SD Settings. Arm builds
enforce4096 bytes for the page-scan frame and256 for the launcher page loader.
See PROJECT_TRACKER.md for current physical acceptance and exact build evidence.

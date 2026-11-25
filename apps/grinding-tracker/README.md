# Grind Tracker

Version 0.6 adds actual Quick Points and corrects theoretical corner generation.
It uses retained forms and cell-level DataGrid updates. Block/point
selection redraws the affected rows or marker patches, map placement redraws
the old/new cursor, and dial edits update the target value only when it changes.
Idle polls do not redraw. Full pages are restored when entering/returning from
another screen. Alt+Tab reverses focus, and Home/End/Delete/caret movement preserve
prefilled values for editing. Saved block format and profile-fit rules are unchanged.

Grind Tracker stores up to eight fixture blocks and 24 points per block. A
block can be created as a nominally dimensioned rectangle/square or drawn as a
closed polygon. Point locations are stored in normalized block coordinates so
the saved overlay remains stable when the block is redrawn.

Two point types are supported:

- **Measured** points contain a signed, real profile measurement.
- **Theoretical** points are clicked locations whose expected profile is
  evaluated from the least-squares best-fit plane through all measured points.

At least three non-collinear measured points with profile values are required
for a valid plane. The app reports an unavailable theoretical value rather than
guessing when the plane is underdetermined.

When the fit has a measurable tilt, the block map draws a level line. It
shows where the fitted plane intersects a horizontal plane at the fitted
height of the block center. A drawn polygon uses its area centroid. The line
is clipped to the block outline. An effectively flat fit has no unique line.

During grinding, either point type can receive the grinder's current dial
height. Each usable point contributes:

```text
point target = grinder dial height + profile at the point ÷ point projection factor
grind target = arithmetic mean of all usable point targets
```

For measured points, `profile at the point` is the entered signed measurement.
For theoretical points, it is the best-fit-plane result. The nominal desired
profile is fixed at zero and is therefore not an input.

Each point has its own unitless projection factor. Leave it at 1 for a flat
surface or for a profile already measured along the grinder's travel. For a
profile measured perpendicular to an angled face, use the cosine of the local
angle from the horizontal. At 45°, a factor of 0.7071 converts +0.0010 in of
profile into approximately +0.001414 in of vertical correction before the
dial is added. On a contoured surface, set the factor separately for each
point. The best-fit plane and grid sort use the original profiles.

New theoretical points (manual or generated corners) start with the arithmetic
mean of **all actual points' projection factors**, rounded to the nearest
millionth. Theoretical factors are excluded from that mean. Actual points whose
profile is still blank are included, since their projection factor is still a
defined value. With no actual points, the explicit default is 1. This is a
creation-time default that remains editable in F3 Point; later actual edits do
not overwrite a theoretical point's factor. The theoretical profile itself is
always recalculated from the actual-profile plane, not from averaged factors.

All blocks, geometry, point names, measurements, dial readings, and the display unit
are stored together in the application-owned `blocks.grnd` record. The format
uses explicit little-endian fields, bounded counts, a version, and CRC-32; saves
use PicoOS's recoverable whole-file replacement service. Version 1 records
receive default point names and factors of 1 when loaded and are saved as version 2 on the next
successful edit.

New blocks use one persistent setup form. The block name is focused immediately,
typing replaces the suggested name, Enter advances through shape and nominal
dimensions, and Create validates the visible values without discarding them.
F1, F2, and F3 select rectangle, square, and drawn polygon respectively.

On a rectangle or square, **F6 Corner** adds four named theoretical points at
the exact corners, skipping theoretical corners already present. Their profiles
come from the best-fit plane; without three non-collinear actual profiles they
show unavailable. Existing actual points at the corners are preserved, not
converted or overwritten. Old actual corners are not silently reclassified.

**F7 Quick** is a separate visible action opening a persistent form:
- Corner inset: four actual points, each inset from both adjoining edges.
- Edge inset: four actual points at the edge midpoints, moved inward.
- Enter the inset in the current units, or include an `in`/`mm` suffix. The
  editable distance has initial focus; Alt+Tab reaches the layout selector.
- Create adds only missing actual points of that layout. Names are generated
  uniquely; F3 Point can change each name, measured profile and projection.
  Measurements/dial readings start blank and projection starts at 1.
- Zero is allowed; positive distances must be less than half both dimensions.
  Stored positions have 0.1% dimension resolution, so distances round to that
  grid. Distances that round onto an edge or collapse onto the center are
  rejected explicitly. Polygons have no dimensional inset action because their
  outlines do not currently carry a physical scale.
- Duplicate locations of the same type are preserved. If there is insufficient
  capacity, no points are added. Cancel makes no changes; save failure rolls
  back the newly generated set. The block still supports at most 24 points.

After placing a point, keep its suggested name (such as P1) or type a name up
to 16 bytes. Names must be unique within the block. F3 Point edits the selected
point's name, measured profile, and projection factor. Theoretical points show
their calculated profile as read-only and have their own editable factor.

F4 Dial opens the block's dial grid at the first blank reading, or at the top
when all readings are filled. Orange identifies actual points (A), and blue
identifies theoretical points (T) in the grid and on the map. The colors stay
the same when dial readings are saved. Rows are ordered by signed profile,
highest first, with unavailable profiles at the bottom. Type a reading and
press Enter to save it
and move down. The grind target updates after each accepted reading. Escape
discards an active draft, then returns to the block map.

The block screen shows F1 through F5 from left to right, with F6 Corner and
F7 Quick on rectangles/squares. All actions are reachable by Tab/Alt+Tab and
Enter as well. The block list maps F1 through F4 to Open, New, Delete and Units.

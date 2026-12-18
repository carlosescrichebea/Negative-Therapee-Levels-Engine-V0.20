# Before/after slider

The comparison icon beside the existing before/after button opens an overlay
comparison. Left is a separate built-in neutral render with camera white balance,
linear tone curves, and no negative inversion, scanner look or other colour/tone
edits. Right is the live editor result. This is a display mode; it does not change
profiles, history, virtual-copy identities or export parameters.

Both sides use the same rotation, flips, crop, perspective, distortion and lens
distortion geometry. Only geometry and the selected RAW frame are copied into the
reference parameters. Lens-profile vignetting and chromatic corrections remain off.
Zoom and pan use the same device-pixel viewport, including HiDPI screens.

Drag the line or centre handle to either edge. Double-click it to centre it.
Release, loss of focus, broken grabs, unmapping and missing-button motion end the
drag. Other editor tools remain available away from the divider.

The reference reuses PreviewHandler and CropHandler with its own staged processor.
The full preview and detailed viewport are cached across divider motion and mode
toggles, and invalidated by geometry/display-profile changes. Tonal/colour edits do
not rerender the neutral side. The reference is released when the image closes;
its cached RAW buffers are independent of the current editor processor. The visible editor starts loading the reference asynchronously after its first
completed preview. A single background loader bounds concurrent RAW reads; it
never owns GTK objects. Both the full preview and detailed viewport are prepared
while the overlay is hidden. Normal toggles then only repaint cached pixels.
An activation before this initial work finishes (or immediately after a geometry
change) still shows a loading indication: disk I/O and processing are not eliminated.
Hidden/closed editor tabs release the independent reference buffers. Cancelled
loads discard their result without calling back into a closed editor. A remapped
editor prepares its cache again. The existing history-based two-pane comparison is preserved;
activating either comparison turns off the other display mode. Switching to the
traditional comparison releases the slider reference to avoid retaining a third
RAW processor.


Cache identity includes effective perspective geometry, not inactive EXIF focal
lengths or control-line annotations. The perspective panel may fill focal length
on its first write even in simple mode; this must not rerender an unchanged
reference. Active camera-based perspective still includes focal length. Display
profile/intent, actual spatial transforms and selected RAW frame invalidate it.
`tools/run_classic_workflow_tests.py` exercises warm first activation, cached tone
edits, hidden zoom changes, normal/negative alignment, load failure and close
during loading. Timings are repaint measurements with the cache already ready.


Histogram delivery takes an owned snapshot before queuing a GUI update and
coalesces pending frames. This avoids dereferencing an old processor's arrays
when rapidly changing photos. The regression exercises all histogram/scope types
with temporary samples freed before idle delivery and with a pending close.

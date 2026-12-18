# Color mixer prototype

Open **Color Mixer** in the Color tab and enable it. Choose Red,
Orange, Yellow, Green, Aqua, Blue, Purple or Magenta. Adjust Hue, Saturation
and Luminance for that family. Each slider has a neutral value of zero and a
range of -100 to +100. Hue's extremes correspond to shifts of -30/+30 degrees
at the selected family's center. The changes blend into adjacent colors.

The slider tracks change with the selected family: hue shows neighboring colors,
saturation blends from gray to color, and luminance blends from dark through
the selected color to light. These are visual guides to the adjustment.

The mixer edits the existing periodic HSV curves, so profiles use the existing
`HSV Equalizer` section and `HCurve`, `SCurve`, `VCurve` fields. Red transitions
smoothly across the hue boundary. Luminance uses HSV value, not HSL luminance;
the existing engine applies saturation and brightness after hue changes.
This is a simplified interface to RawTherapee's processing, with a response
that can differ from Lightroom's color mixer.

Expand **Curves** to edit the curves directly. If an existing
profile or an advanced edit uses a curve that the eight sliders cannot exactly
represent, that channel's mixer slider is disabled and the original curve is
preserved. Other compatible channels remain editable. **Reset**
explicitly clears all three curves and all eight families to neutral. Undo
restores the previous curves through the existing history system.

Batch editing uses the advanced curve controls; the simplified mixer is disabled.

## Validation

`tools/test_colormixer_ui.cc` is a GTK regression executable linked against the
GUI target objects except `main.cc.o`. Like the other UI regression checks it
takes a resource executable path; its second argument is a temporary `.pp3`
path. An optional third argument saves red and blue previews as PNG images when
run from the repository root. It checks actual periodic curve evaluation, independent families and
channels, profile save/reload, restoring prior parameters, preserving custom
curves, reset and batch editing restrictions.

For visual review, adjust several families on a photo with varied colors,
compare before/after, try undo/redo, save/reopen the profile and export. Compare
with the advanced curves, especially near red's hue boundary.

Build and stage before packaging on macOS:

```sh
cmake --build build --target rawtherapee rawtherapee-cli -j 4
cmake --install build --prefix "$PWD/build/Release"
cmake --build build --target macosx_bundle
```

On macOS the app reads its translations and other resources relative to its
executable, so a development bundle can be opened outside `/Applications` without
loading resources from a different installed version. The standalone CLI retains
the installed-app fallback when it has no adjacent resource directory.

`tools/test_bundle_resources.cc` checks normal option loading and the eight Spanish
color names using this bundle path resolution. Stage its executable in
`build/Release/MacOS`, run it via a symlink from another working directory with
Spanish selected in temporary `RT_SETTINGS`, then remove the test executable
from the staging directory before packaging.

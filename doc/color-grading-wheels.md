# Color grading wheels prototype

In the Color tab, enable **Color Toning**. **Color wheels** is the first method
and the default for new parameters. Profiles with an explicitly saved method
retain their selection when color toning is active. If color toning is disabled,
opening the tool starts on the wheels even if an older profile stored a different
method. Batch editing retains the stored method. In Spanish this is **Ruedas de color** in the existing color toning tool.

The enlarged controls occupy 280 × 264 logical pixels, with a color disc about
216 pixels across (previously 132). Each wheel controls one tonal range. The angle selects hue and distance from
the center controls the strength of the correction. The existing RGB sliders
below each wheel remain available for precise adjustments. Their tracks show
cyan–red, magenta–green and yellow–blue gradients with a neutral gray center,
replacing the endpoint circle icons. Hover over a slider to see the color pair. The tool's Strength
control scales the overall effect; Preserve luminance uses the existing
color balance luminance preservation.

- Drag inside a wheel to adjust it; dragging past its edge clamps strength.
- Drag the left handle vertically to change strength while preserving hue.
- Drag the right handle vertically to change hue while preserving strength.
- Double-click a side handle to reset only that control (strength to zero or hue to red).
- Double-click a wheel or press Home while it has focus to reset its RGB channels.
- Left/Right change hue; Up/Down change strength. Shift increases the step.
- The existing Neutral button resets all three channel groups and their luminance
  sliders to their defaults.

The **Luminance** slider under each wheel lightens or darkens that tonal range.
Its track, numeric value and reset button use the same row layout and width as
the RGB sliders; the label sits above that row.
Zero is neutral; negative values darken and positive values lighten. Smooth
transitions between ranges avoid hard boundaries. The overall Strength scales
this adjustment too. Preserve luminance applies to the color correction and
does not cancel these explicit luminance changes.

This is a wheel interface to RawTherapee's existing `Splitco` processing method,
not an implementation of Lightroom's processing algorithm. It uses the same
nine RGB profile fields, plus `GradingLuminance0`, `GradingLuminance1` and
`GradingLuminance2` in the `ColorToning` profile section. The new fields default
to zero, so old profiles keep their processing behavior. Older versions of
RawTherapee ignore the new luminance fields. Editing a wheel preserves the common RGB offset of an existing slider
setting; resetting it clears that offset too. Wheels are disabled during batch
editing, where the existing sliders support additive changes.

There is no separate global wheel or blending/balance control in this prototype.
Color weighting uses the existing engine. Luminance uses smooth, overlapping
shadows/midtones/highlights weights measured in the working RGB profile and
applies equal gains to all three channels. At 100% Strength the luminance range
is -2 to +2 stops at the center of each tonal range.

## Manual verification

1. Open a photo with visible shadows, midtones and highlights. Enable the tool
   and select the wheels method. Try cool shadows and warm highlights, then
   change the overall strength and luminance preservation.
2. Move each wheel and check that its three RGB sliders follow. Edit the sliders
   and check that the wheel marker follows, including an all-equal RGB setting.
3. Check double-click reset, Home, arrow keys and Shift. Drag beyond the wheel
   edge and release; subsequent pointer motion must not change the setting.
4. Undo/redo and switch images; confirm that wheels and sliders restore together.
5. Save and reopen a `.pp3`, then export the image. Check that the correction
   survives and that a pre-existing `Splitco` profile renders as before.
6. Check that other color toning methods retain their controls, and that batch
   editing leaves wheels disabled while RGB sliders remain usable.

Build the executables before packaging on macOS:

```sh
cmake --build build --target rawtherapee rawtherapee-cli -j 4
cmake --install build --prefix "$PWD/build/Release"
cmake --build build --target macosx_bundle
```

`tools/test_gradingwheel_ui.cc` checks the larger allocation, independent side
handles with integer RGB round-tripping, out-of-bounds clamping, release behavior,
double-click reset and preservation of existing common RGB offsets. Link it
against the GUI objects except `main.cc.o` and run from the repository root.
An optional PNG path saves a preview.

Luminance checks: `tools/test_grading_luminance.cc` validates the tonal operation;
`tools/test_grading_luminance_pipeline.py` exports a grayscale ramp through the
CLI, including B&W processing and PP3 round-tripping;
`tools/test_grading_luminance_ui.cc` checks independent sliders, history,
restoration, reset and partial-profile copying. Luminance sliders are disabled
in batch mode.

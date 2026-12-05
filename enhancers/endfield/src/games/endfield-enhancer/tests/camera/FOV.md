# First-person horizontal FOV

The existing `CameraFirstPersonFOV` / Field of View setting now represents horizontal
degrees with a default/reset value of 90; its name, range and existing saved values
are unchanged. The camera push
uses Unity's `Camera.HorizontalToVerticalFieldOfView` with the live output camera
aspect ratio. Transition blending operates on the converted vertical value, and
freecam uses the same conversion when first person is selected. Other FOV controls
retain their previous meaning. Missing APIs/cameras or invalid ratios preserve the
incoming native FOV.

Run `camera_fov_test.cpp`, `camera_free_test.cpp` and `camera_transition_test.cpp`.
After building the Release `endfield-enhancer` target, restart and check first person
at 90 degrees on 16:9 and ultrawide, resize the viewport, and toggle its FOV override.
Check transitions to third person during combat, dialogue, and freecam. At 16:9,
90 horizontal degrees corresponds to approximately 58.72 vertical degrees. Existing
saved values are now horizontal, so the same number produces a narrower view on a
landscape display. Confirm default/ARPG/top-down FOV controls remain unchanged.

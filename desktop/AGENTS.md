# Mobi2Dev desktop UI

When adding or changing a visible control, follow the shared theme in
`appearance.h`. Reuse the control helpers in `libraryviews.cpp` and use
`appearance::CheckBox` for checkboxes. Keep styling for new control types
in the shared theme so native Qt defaults do not stand out on dark panels.

Align wrapped help text with the control label. Keep the indicator, label
and hint spacing consistent across screens. Preserve keyboard navigation,
visible focus, and accessible names and descriptions.

Review both Blue / Orange and Purple / Pink at the normal window size and
at 820 × 560. Check the relevant states, including unchecked, checked,
hover, keyboard focus and disabled. Use the fake connector in
`tests/library_flow_test.cpp` for device screens.

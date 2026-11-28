# tools/v1-capture — reference data from the v1 build (the oracle)

v2's GUI must reproduce v1's pixels (plan §12.1). This one-off program is compiled **against a built v1 checkout**
(JUCE and all, v1's own compile and link lines) and writes what v2 compares with:

- `atlas-inter-4.1-<scale>.bin`: v1's glyph atlas (JUCE + FreeType rasterising `resources/fonts`), in v1's
  atlas-cache format 3. The 0.625 and 1.0 files are committed in `resources/atlas/`.
- `reference-<w>x<h>-v<n>[-damage].rgba`: v1's soft renderer drawing the reference DrawList
  (`tests/unit/gui/RenderFixtures.h`), raw 0x00RRGGBB pixels. Their FNV-1a 64 hashes are in
  `tests/unit/gui/test_render_parity.cpp`.

It is not part of the v2 build and v2 does not link JUCE (decision D1); v1 is used here only as the reference, like the
research models behind the audio goldens. Run:

    tools/v1-capture/build.sh <v1-checkout> <v1-build-dir> <out-dir>

The committed data was captured from `feat/external-audio-interface` e971b41 (the tree in `legacy/`), build
`host-fast` (x86-64, gcc, -O3). The atlas at 0.625 is byte-identical to the cache file the v1 app writes on the unit's
panel size.

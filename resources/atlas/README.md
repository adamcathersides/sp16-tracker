# resources/atlas — the offline glyph atlases

The GUI draws text from pre-rasterised 8-bit coverage atlases, one per surface scale (`gui/render/GlyphAtlas.h`); no
font engine runs at run time.

| file | scale | used for |
|---|---|---|
| `atlas-inter-4.1-0.625.bin` | 0.625 | the unit's 800 × 480 panel (1280 × 768 canvas × 0.625) |
| `atlas-inter-4.1-1.bin` | 1.0 | the full canvas (desktop window, snapshot tests) |

Format: v1's atlas cache format 3 (magic `SXATLAS`, endianness tag, builder key, scale, size, style metrics, per style
the direct table U+0020…U+017F and the sorted symbols of `src/gui/render/Charset.h`, the pixels, an FNV-1a 64
checksum).

Provenance: written by v1's builder (`ui::GlyphAtlas::build`, JUCE on FreeType) from the font subsets in
`resources/fonts/` (Inter 4.1, OFL 1.1; DejaVu Sans 2.37 symbol subset, Bitstream Vera terms; licences there), with
`tools/v1-capture` against `feat/external-audio-interface` e971b41, so v2's text is pixel-identical to v1's
(`tests/unit/gui/test_render_parity.cpp`). These files are font renderings under the same licences as the fonts.

Changing a font, a token text style or the charset means rebuilding these files (and the parity references). A
JUCE-free `tools/gen_atlas` (plan §3.3) will replace the v1 builder; its first output becomes the new reference.

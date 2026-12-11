# deck::render: the 2D drawing every SP-16 app's GUI uses. A frame is a DrawList (fills, strokes, text, images on the
# canvas, 1280 x 768 unless the app sets its own); backends draw it, redrawing only what changed: the software
# rasteriser into a hal FrameBuffer, the GLES2 renderer through hal's Gles2Api, the offscreen renderer into memory
# (tests, snapshots). Text comes from a
# GlyphAtlas file (resources/atlas of the app, or one it embeds and registers).
deck_module(render
    SOURCES
        Damage.cpp
        GlesRenderer.cpp
        GlyphAtlas.cpp
        OffscreenRenderer.cpp
        SoftRasterizer.cpp
    DEPS deck::hal)

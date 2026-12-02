// The glyph atlas the unit's build carries inside the program (EmbeddedAtlas.cpp), handed to deck's GlyphAtlas.
#pragma once

namespace gui
{
// Registers the embedded atlas, if this build has one, before the first atlas load. [message thread, at start-up]
void registerEmbeddedAtlas() noexcept;
} // namespace gui

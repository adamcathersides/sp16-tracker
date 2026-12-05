// The atlas built into the program. APP_EMBED_ATLAS_0625 (set by src/gui/CMakeLists.txt for the unit's build) names the
// 0.625 atlas file, which the assembler includes as read-only data; registerEmbeddedAtlas() hands it to deck's
// GlyphAtlas (embedded(0.625)). Other builds carry none and load resources/atlas from disk.
#include "gui/EmbeddedAtlas.h"

#include "deck/render/GlyphAtlas.h"

#if defined(APP_EMBED_ATLAS_0625)
// Global (hidden) labels: with LTO the asm and its references can end up in different link-time partitions.
asm(".section .rodata\n"
    ".balign 16\n"
    ".globl freesp16_atlas_0625_begin, freesp16_atlas_0625_end\n"
    ".hidden freesp16_atlas_0625_begin, freesp16_atlas_0625_end\n"
    "freesp16_atlas_0625_begin:\n"
    ".incbin \"" APP_EMBED_ATLAS_0625 "\"\n"
    "freesp16_atlas_0625_end:\n"
    ".previous\n");
extern "C" const unsigned char freesp16_atlas_0625_begin[];
extern "C" const unsigned char freesp16_atlas_0625_end[];
#endif

namespace gui
{
void registerEmbeddedAtlas() noexcept
{
#if defined(APP_EMBED_ATLAS_0625)
    deck::render::GlyphAtlas::setEmbedded(0.625f, {freesp16_atlas_0625_begin, freesp16_atlas_0625_end});
#endif
}
} // namespace gui

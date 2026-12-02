# core: the instrument's fixed dimensions (Limits.h), its strong index types and scopes (Types.h), the file-name rule
# (Names.h) and the sampler's capture ring (CaptureHub.h). App-side vocabulary on top of base; the deck layers (base,
# hal, platform) never include it.
app_module(core SOURCES Names.cpp DEPS deck::base)

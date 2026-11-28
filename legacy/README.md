# legacy/ — the v1 tree, kept for porting only

This folder holds the freesp16 v1 sources, tests, tools and build files exactly as they were at
`feat/external-audio-interface` e971b41. It is **not built** on `v2/main`.

v2 is written from the ground up (see `docs/v2/integration-plan.md`). Code that the plan marks as "port" is moved out
of here with `git mv` into its v2 location and then adapted, so its history is kept; everything left here at cutover
(phase P12) is deleted. JUCE was removed (decision D1), so this tree can no longer be configured on its own: build v1
from `main` or the v1 branches instead.

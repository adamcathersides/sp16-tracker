# Tracker mode (fork of freesp16)

A Renoise / M8-style tracker workflow for freesp16 on the Pioneer TORAIZ SP-16. Personal fork, AGPL-3.0 like upstream.

- DESIGN.md — the design (option B: tracker features on freesp16's model; phases B1 … B4, phrases).
- STATUS.md — progress log: what each commit did, what was verified, known gaps.

Upstream: https://github.com/freesp16/freesp16 (remote `upstream`). The SP-16 build needs a deck checkout next to this
one (`../deck`, commit 8d3297f) and the `sp16-toolchain:v2-gcc13` Docker image (`docker build -t
sp16-toolchain:v2-gcc13 ../deck/toolchains/sp16`); see the top-level README for the build commands.

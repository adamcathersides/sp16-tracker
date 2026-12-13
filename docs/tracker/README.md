# Developer notes (sp16-tracker)

The user manual is the Starlight site in `site/` (published to GitHub Pages). This folder holds the notes for
working on the code:

- STATUS.md — the progress log: what each change did, what was verified, known gaps.
- DESIGN-v2.md — the tracker-first design (decisions, model, engine, UI) and the plan it was built in.
- CLEANUP.md — the dead-code clean-up (what was removed, what is left).
- WEB-DISPLAY.md — the web display (DrawList over a WebSocket, input, lamps).
- WEBRTC.md — browser audio over WebRTC (findings, integration).

Build and test commands: the top-level README and CLAUDE.md. deck (the hardware / OS layer) is in `deck/`; the SP-16
build uses the `sp16-toolchain:v2-gcc13` Docker image (`scripts/unit-build.sh`).

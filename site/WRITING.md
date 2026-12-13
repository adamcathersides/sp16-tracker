# Writing the manual

The manual is a Starlight site. Pages are in `src/content/docs/`; the sidebar (the manual's map) is in
`astro.config.mjs` — a new page must be added there. Preview: `npm install`, then `npm run dev` (in `site/`).
Screenshots come from the firmware's own drawing code: `scripts/manual-shots.sh` writes them to
`site/src/assets/shots/`.

## Voice

- Write for a musician holding the unit, not a programmer. Plain words, short sentences (under ~20 words), second
  person, imperative: "Press **REC**." not "The user may press REC in order to…".
- Open each page with one or two sentences: what this is and when you would use it. Then the details.
- One idea per section. H2 for sections, H3 at most below them. If a page needs H4, split it.
- Say what happens, then why only if it helps: "STOP silences every track at once, one-shot samples included."
- Never name other products (other trackers, other grooveboxes, DAWs). No personal data: example addresses are
  `192.168.1.20`; paths start with `~/`.
- Don't invent behaviour. Everything comes from the existing manual or the code. When unsure, leave it out.

## Markup

| What | How | Example |
|---|---|---|
| A panel key or knob | `<kbd>` | `<kbd>SHIFT</kbd> + <kbd>REC</kbd>` |
| A knob by number | `<kbd>` with its strip name | `knob 2 <kbd>TRK·INS</kbd>` |
| A screen or page | bold capitals | `**TRACKER**`, `**INSTRUMENT MENU**` |
| An on-screen button / row / setting | bold | `**SAVE AS**`, `**UTILITY › SYSTEM › NETWORK**` |
| What the screen shows in a cell / readout | code | `` `C-4 01` ``, `` `EDIT ON` `` |
| A computer key (desktop / USB keyboard) | `<kbd>` | `<kbd>Ctrl</kbd> + <kbd>C</kbd>` |

- Menu paths use `›`: **UTILITY › SYSTEM › NETWORK**.
- Step-by-step instructions use Starlight's `<Steps>` (the page must be `.mdx`):

  ```mdx
  import { Steps } from '@astrojs/starlight/components';

  <Steps>
  1. Press <kbd>STEP 1</kbd>. Slot 01 lights white.
  2. Press <kbd>STEP 1</kbd> again to open **LOAD INSTRUMENT**.
  </Steps>
  ```

- Asides: `:::tip` (a shortcut or a nicer way), `:::note` (good to know), `:::caution` (you could lose work or
  something won't work), `:::danger` (security). Keep them to a few lines; don't stack them.
- "Control → what it does" goes in a two-column table.
- Images: `![What the screen shows](~/assets/shots/tracker.png)`. Alt text says what is on the screen.
- Links between pages are root-absolute with the base and a trailing slash:
  `[slices](/sp16-tracker/instruments/slices/)`, `[POOL](/sp16-tracker/instruments/pool/#the-pool-panel)`.
- Other components available in `.mdx`: `Card`, `CardGrid`, `LinkCard`, `Tabs`/`TabItem`, `Badge`
  (`import { … } from '@astrojs/starlight/components';`).

## Frontmatter

```yaml
---
title: Entering notes          # sentence case; screen names stay in capitals
description: One line, shown in search results and link previews.
---
```

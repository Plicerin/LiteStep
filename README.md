# LiteStep project site

This branch contains the Windows 11 project page. GitHub Pages serves the static files in **docs/** on **gh-pages**. There is no runtime service, analytics, or client-side dependency. Open `docs/index.html` directly for an offline review.

## Editing

- The home and theme page templates are `index.html` and `themes.html` at the repository root. The shared page layout, document list, links and search index are in `build.py`.
- Edit the announcement, desktop guides and credits under `content/`. Keep the project status in the home page, announcement, theme page, guides and shared footer consistent.
- Six reference and tutorial pages come from `docs/downloads/LiteStep-Theme-Kit-v1.zip`. Update that archive and `Harbor.zip` together. Include only reviewed public documents and theme data. Review screenshots for private information.
- Static assets live in `docs/assets/`. Use relative links throughout so the same build works under the project URL and from disk.

## Build and check

Use Python 3.10 or later with markdown-it-py 4.0.0. Run the following from this branch's root.

```sh
python -m pip install markdown-it-py==4.0.0
python build.py
python verify.py
```

Review the generated files in `docs/` and commit them with the changed sources. Check the four detail views, the Start button states, searches for specific setting names and both ZIP downloads. The verifier checks local links, anchors, allowed file types, the theme archive contents and common private path markers. It cannot replace visual review. Keep release binaries and internal review material outside this branch.

See [credits and license scope](content/credits.md).

## GlassMetrics tour

The homepage uses four sets of transparent PNGs in `docs/assets/metrics/`. They come from the GlassMetrics off-screen SLATE renderer with fixed example readings, dark Strata backdrop, and scale 1.6. Use CPU, Memory and Disk with the capitalization shown in the filenames. For the inward set the outer panels turn 32 degrees toward the middle at pitch -10 degrees. The middle faces forward. The left and right sets turn all three panels 26 degrees at pitch 8 degrees. The front set has zero rotation.

The browser uses the front images for continuous perspective rotation. The page reads no local system counters. Check all four presets, individual dragging, arrow keys and double-click or Home to reset. Keep renderer build files out of the site.

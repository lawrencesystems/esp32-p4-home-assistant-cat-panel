# Third-party assets in this project

This directory originally contained two font files. **They are not committed**,
because they are licensed to us by their authors, not by this project, and
redistributing them requires shipping their licence text verbatim.

Both are freely obtainable, and the build only needs them at asset-generation
time.

| File | Licence | Copyright | Where to get it |
|---|---|---|---|
| `materialdesignicons-webfont.ttf` | Apache-2.0 | Material Design Icons, Google LLC | `https://cdn.jsdelivr.net/npm/@mdi/font/<version>/fonts/materialdesignicons-webfont.ttf` |
| `Nunito-Black.ttf` | OFL-1.1 (SIL Open Font License) | Vernon Adams et al. | `https://fonts.google.com/specimen/Nunito` |

## Why they are excluded

**Material Design Icons** is Apache-2.0, which is compatible with this project's
license. Bundling it is permitted provided the copyright and licence notice
travel with it.

**Nunito** is under the SIL Open Font License 1.1. The OFL permits bundling and
redistribution, but it has two clauses worth knowing before you vendor it:

- You may not distribute a **modified** version under a reserved font name.
- The font may not be **sublicensed**. You cannot relicense it as part of this
  project's terms.

Excluding both files sidesteps the question entirely and keeps the repository
free of third-party binaries.

## If you would rather ship them

That is legal for both licences. If you do, add a `fonts/LICENSES.md` containing
the full Apache-2.0 text for Material Design Icons and the full OFL-1.1 text for
Nunito, then remove the `*.ttf` rule from `.gitignore`.

## Note on the icon set

The panel renders its icons from the MDI webfont, and only the glyphs actually
used are compiled in (see the `glyphs:` list in `house/assets.yaml`). The webfont
has no ASCII coverage, so a bare `file:` reference without an explicit glyph list
will not build.

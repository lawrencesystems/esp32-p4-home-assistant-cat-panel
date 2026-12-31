# License

Copyright (c) 2026 Tom Lawrence

This project is released under **more than one license**, because it contains
three kinds of content with different obligations. Each applies to the files
listed below.

---

## 1. Code — Apache-2.0

The YAML configuration, C/C++ headers, Python and JavaScript sources are licensed
under the **Apache License, Version 2.0**.

See [`LICENSE`](LICENSE) for the full text.

You may use, modify, distribute and sell this code, commercially or not, provided
you retain the copyright and licence notices and state significant changes.
Apache-2.0 also includes an explicit patent grant from contributors, which is why
it is preferred over MIT for hardware and protocol work.

**Applies to:**

- `crowpanel-101.yaml`, `sim-panel.yaml`
- `house/*.yaml`, `house/*.h`
- `tools/*.py`, `tools/art/*.js`
- `README.md` and other documentation

---

## 2. Cat sprites and artwork — CC-BY-4.0

The cat illustrations in `sprites/` and the drawing that generates them are
original artwork, released under the **Creative Commons Attribution 4.0
International** license.

See [`LICENSE-ART`](LICENSE-ART) for the full text, in summary:

You may share and adapt the artwork for any purpose, **including commercially**,
provided you give appropriate credit, link to the license, and indicate if changes
were made.

**Applies to:**

- `sprites/*.png` and `sprites/manifest.json`
- The cat drawing and pose baker in `tools/art/`

Credit suggestion: *Cat artwork by Tom Lawrence, CC-BY-4.0.*

---

## 3. Third-party assets — not licensed by this project

Two font files and the icon set they come from belong to their authors. **This
project does not license them and cannot.**

| Asset | Licence | Owner |
|---|---|---|
| Material Design Icons webfont | Apache-2.0 | Google LLC |
| Nunito (Black weight) | OFL-1.1 | Vernon Adams et al. |

The font files are **not committed** to this repository. See
[`fonts/LICENSES.md`](fonts/LICENSES.md) for what each one is, its licence, and
where to obtain it.

Material Design Icons is Apache-2.0 and therefore compatible with section 1.
Nunito is under the SIL Open Font License, which prohibits sublicensing and
restricts redistribution under a reserved name when modified. Bundling it is
permitted with its licence text; this project opts to exclude it instead.

The underlying **LVGL** graphics library, pulled in by ESPHome at build time, is
also MIT-licensed by its authors and is not part of this repository.

---

## Not included in this repository

`secrets.yaml` and `firmware.factory.bin` are excluded by `.gitignore` and must
never be committed.

`firmware.factory.bin` is a **full flash image containing the WiFi credentials and
the ESPHome API key**. Publishing it would hand anyone network access and the
ability to control or reflash the panel. See `.gitignore` for the full reasoning.

---

## Questions

Open an issue, or contact Tom Lawrence.

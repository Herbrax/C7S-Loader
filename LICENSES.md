# Licences

This file summarises the licensing of C7S-Loader and the third‑party components it
uses. It is a summary, not legal advice. Always check each upstream repository for
the authoritative licence text.

## This project

- **C7S-Loader** is distributed under the **GNU General Public License v3.0**
  (see [`LICENSE`](LICENSE)).
- Copyright © the C7S-Loader authors.

## Bundled / linked third‑party components

| Component | Used for | Licence |
|---|---|---|
| **libnx** (switchbrew) | Switch homebrew runtime | ISC |
| **devkitPro / devkitA64** | build toolchain | mixed (see devkitPro) |
| **GNU libmicrohttpd** | embedded HTTP server | LGPL‑2.1‑or‑later |
| **Dear ImGui** (Omar Cornut) | UI (`vendor/imgui`) | MIT |
| **Proggy Clean TT** (Tristan Grimmer) | font | per upstream (Proggy) |
| **RecurCiv / Plume USB composite** | USB HID backend | per upstream |

## Payload content bundled as preloads

The shipped `.C7S` payloads are built from upstream projects. Their licences are
those of the upstream authors; where a payload embeds or derives from their code,
their terms apply.

| Payload | Derived from | Upstream licence |
|---|---|---|
| `CivSwitch-RemoteJSLoader-persist.C7S` | CivSwitch / CivSwitchFS work (Gezine, s8n, ItsNerisma) | see upstream |
| `CivSwitch-KaiHEN-Start.C7S` | CivSwitchFS‑kaiHEN (s8n) | GPL‑2.0 / MIT (per repo) |
| `CivSwitch-KaiHEN-Persist.C7S` | CivSwitchFS‑kaiHEN (s8n) | GPL‑2.0 / MIT (per repo) |
| `Seedsow-KaiHEN-Artemis.C7S` | seedsow-fs-kaihen (Malev0), seedsow-semi-untethered (rushinz) | see upstream |
| `CIV7-RemoteJSLoader.C7S`, `CIV7-Reach-Chat-Input.C7S` | CivSwitch (Gezine) | see upstream |
| Artemis launcher files (served, not embedded) | alula/switch-artemis-launcher | see upstream |

## kaiHEN / ns2jb

kaiHEN, ns2jb and the code ported from them are distributed under **GPL‑2.0** by
their authors (`ouncebrew/kaihen`, `kurumuz`, `pepsipu`). This project does not
relicense them.

## Notes

- GPL‑2.0‑only components (kaiHEN/ns2jb) are **not** relicensed under this
  project's GPL‑3.0; they remain under their own terms. If you redistribute a
  combined work, review the compatibility of GPL‑2.0‑only and GPL‑3.0 code.
- If an entry above is wrong or incomplete, open an issue and it will be
  corrected.

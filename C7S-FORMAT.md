# The `.C7S` file format

A `.C7S` file is a small text container that tells **C7S-Loader** what to do. It is
not Lua, JavaScript or a binary: it is a header plus a body of instructions or
payload text. The app reads the header to pick a *mode*, then interprets the body.

- **Encoding:** UTF-8. A UTF-8 BOM is tolerated. CRLF and LF both work.
- **Maximum size:** 4 MiB (`C7S_MAX_BYTES`).
- **Extension:** `.C7S` (case-insensitive). `.SLE` is a separate, headerless format.

---

## 1. Structure

```text
<Title> - <Type>[ - <Type2>][ - desc:"<description>"]
---BEGIN---
...body...
---END---
```

- **Line 1 — header.** Fields are separated by ` - ` (space, hyphen, space).
  - The **first field** is the title (free text, truncated to 128 bytes).
  - Any following field that matches a **type token** adds that type.
  - `desc:"..."` may appear anywhere; it is captured as the description
    (256 bytes). Unknown fields are ignored.
  - Type tokens are **case-insensitive**.
- **Line 2 — `---BEGIN---`.** Required for a normal (headered) file. If it is
  missing, the whole file is treated as body.
- **Body.** Everything after `---BEGIN---` up to `---END---` or end of file.
  Trailing empty lines are stripped.
- **`---END---`** is optional and ends the file early.

If the header declares no recognised type, the app falls back to sniffing:
a body whose first line starts with `@` is a **Script**, otherwise **Text**.

---

## 2. Types at a glance

| Token | Meaning | Transport |
|---|---|---|
| `Text` | Type each body line, then press Enter | USB HID keyboard |
| `Civ7LDN` | Inject body lines into Civ 7 chat | LDN (local wireless) |
| `Script` | Timed keyboard/gamepad macro (`@wait`, `@key`, `@pad`) | USB HID |
| `JS Payload` | JavaScript + optional template for the Civ 7 RemoteJS loader | Wi‑Fi (`:9026`) |
| `Artemis Payload` | Ordered HTTP operations for the Seedsow Artemis loader | Wi‑Fi (`:8080`) |
| `SLE` (token) / `.SLE` (extension) | Seedsow line‑editor text chunks | USB HID |

A file may carry two types (e.g. `Text - Civ7LDN`).

---

## 3. `Text` mode

Each non-empty body line is typed as text and **Enter** is pressed after it.

```text
Hello - Text
---BEGIN---
hello from C7S-Loader
second line works
---END---
```

Timing: 40 ms key hold, 40 ms gap on repeated keys, 40 ms Enter, 250 ms between
lines.

---

## 4. `Civ7LDN` mode

Body lines are Civ 7 chat messages (the CivSwitch technique). A file may be
`Text - Civ7LDN` so it can be delivered either over USB chat or over LDN.

- **`Civ7LDN` only** → the **LDN** screen injects the lines into Civ 7 chat over
  local wireless (no USB, no router, no 90DNS). Requires the app to run in
  **Applet mode** or over Civ 7 on the Switch 1.
- **`Text - Civ7LDN`** → the **Scripts** screen types it over USB with the chat
  choreography:

```text
(a preamble of 5 × A, 800 ms apart)
per line: Esc → pad A → type the line (40 ms/key) → Enter → 200 ms → Enter
then, for the next line: 800 ms → pad A
```

Each line should stay ≤ ~250 characters (the web converter reserves ~10 chars
for an `i/N` progress prefix).

---

## 5. `Script` mode

A timed macro. The last keyboard/gamepad state stays active until another
directive changes it; `@wait` holds the current state for N milliseconds.

```text
My Macro - Script
---BEGIN---
@wait 500
@key 0 4
@wait 80
@key 0 0
@wait 500
@pad 4 8 128 128 128 128
@wait 80
@pad 0 8 128 128 128 128
---END---
```

### Directives

| Directive | Effect |
|---|---|
| `@wait <ms>` | Hold the current key/pad state for that many ms |
| `@key <modifier> <key>` | Set keyboard state (`@key 0 0` releases all keys) |
| `@pad <buttons> <hat> <lx> <ly> <rx> <ry>` | Set gamepad state (sticks 0–255, centre 128) |

**Modifier bits:** L‑Ctrl 1, L‑Shift 2, L‑Alt 4, L‑GUI 8.

**Common HID keys:** A–Z `4`–`29`, 1–9 `30`–`38`, 0 `39`, Enter `40`, Esc `41`,
Backspace `42`, Tab `43`, Space `44`, `-` `45`, `=` `46`, `[` `47`, `]` `48`,
`\` `49`, `;` `51`, `'` `52`, `` ` `` `53`, `,` `54`, `.` `55`, `/` `56`,
arrows Right/Left/Down/Up `79`/`80`/`81`/`82`.

**Pad buttons:** Y 1, B 2, A 4, X 8, L 16, R 32, ZL 64, ZR 128, Minus 256,
Plus 512, L3 1024, R3 2048, Home 4096, Capture 8192.

**Hat:** Up 0, Up‑right 7, Right 6, Down‑right 5, Down 4, Down‑left 3, Left 2,
Up‑left 1, Neutral 8.

Neutral pad: `@pad 0 8 128 128 128 128`.

---

## 6. `JS Payload` mode (Civ 7 RemoteJS)

A combined JavaScript payload plus an optional base64 template, delivered to the
Civ 7 RemoteJS loader on TCP `:9026`.

```text
CivSwitch KaiHEN Start - JS Payload
---BEGIN---
---MODE--- chain
---JS---
(async () => { /* … JS … */ })();
---END---
```

Sections and directives:

| Item | Meaning |
|---|---|
| `---MODE--- tpl` | (default) upload the template to `window.__tpl`, then run the JS |
| `---MODE--- stagechunk` | persist flow: bootstrap → `stageChunk` → `installFromTemplate` |
| `---MODE--- chain` | one‑shot chain: long timeout, waits for HEN markers |
| `---JS---` | start of the JavaScript body |
| `---TEMPLATE---` | start of the base64 template (optional; not used by `chain`) |
| `---END---` | end of file |

Delivery:

- **`tpl`** — the template is sent in ~400 KB chunks as
  `(window.__tpl=window.__tpl||[]).push('…')`, then the JS is evaluated and the
  app waits for `INSTALL DONE`.
- **`stagechunk`** — the JS (bootstrap) is evaluated with `log("Installer ready.")`
  appended; the template is then sent as
  `window.__cfsPersistInstaller.stageChunk("…",i,offset,"…")`; finally the app
  runs `installFromTemplate()` and waits for `Installed. Restart the game`.
- **`chain`** — the JS is evaluated with a long timeout; success is the loader
  printing `HEN IS RUNNING` or `You just Civ Sevened`.

Notes: the reader is raw‑byte based. Avoid body lines that are exactly the
markers above.

---

## 7. `SLE` — Seedsow line editor (headerless)

A `.SLE` file (or a `.C7S` whose type is `SLE`) is a **bare list of text lines**,
one per Seedsow line‑editor entry, each **≤ 32 characters**:

```text
local PC_IP="192.168.18.25";
local TARGET_SLOT=9;
local PC_PORT=39393;
if debug and debug.sethook the
…
```

The app types each line over USB, then presses **Plus, Plus, X** to confirm and
re‑open the line editor. Current timing: 300 ms pad hold, 1500 ms gaps, 750 ms
settle. Concatenating all lines reproduces the original source.

---

## 8. `Artemis Payload` mode (Seedsow Artemis loader)

A ordered set of HTTP operations replayed against the Seedsow Artemis launcher
(`http://<console>:8080`).

```text
Seedsow kaiHEN semi-untethered - Artemis Payload - desc:"console-only chain"
---BEGIN---
---PUT s2_rt.lua
<raw Lua bytes…>
---DELETE core2.lua
---EVAL
<raw Lua for POST /eval…>
---END---
```

| Directive | Request |
|---|---|
| `---PUT <name>` | `PUT /save?path=<name>` with the following body |
| `---DELETE <name>` | `DELETE /delete?path=<name>` |
| `---EVAL` | `POST /eval` with the following body |

The body of a `PUT`/`EVAL` runs until the next directive or `---END---`, kept
verbatim. Each `PUT` must fit the launcher's body cap (~28,672 bytes per file).

---

## 9. Placement and shipped files

All payloads live beside the app:

```text
sdmc:/switch/c7s-loader.nro
sdmc:/switch/C7S-Loader/
    CIV7-RemoteJSLoader.C7S
    CIV7-Reach-Chat-Input.C7S
    CivSwitch-RemoteJSLoader-persist.C7S
    CivSwitch-KaiHEN-Start.C7S
    CivSwitch-KaiHEN-Persist.C7S
    Seedsow-KaiHEN-Artemis.C7S
```

On first launch the app writes any missing shipped payloads into
`C7S-Loader/`. The web app uploads **only `.C7S`**; the `.nro` self‑update uses
`POST /api/update`.

> Security: the Artemis launcher's `POST /eval` runs Lua with no authentication.
> Treat payloads and your LAN as trusted.

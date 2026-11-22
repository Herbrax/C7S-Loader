# C7S-Loader — feature overview

C7S-Loader is a Switch 1 homebrew that drives a Switch 2. It presents itself as a
USB HID **gamepad + keyboard** (RecurCiv composite) for typing and gamepad input,
and also talks over Wi‑Fi to the Civ 7 and Seedsow exploitation stacks.

UI resolution is 1920×1080. The app opens on the **Choose a tool** home screen.
**B** returns to the home screen from any tool. The top‑right USB/Wi‑Fi chip is
hidden on the home screen; L/R do nothing.

---

## Home — “Choose a tool”

Four primary tools (cards) plus a **TOOLS** row:

| Card | Opens |
|---|---|
| **Civ 7 – LDN Chat Injection** | LDN screen |
| **Civ 7 – Remote JS Loader** | RemoteJS screen |
| **Seedsow – Save Updater** | Artemis sidecar installer |
| **Seedsow – Artemis Loader** | Artemis HTTP payload push |

Tools row: **Scripts**, **Live input**, **Webapp**.

---

## Scripts (USB macros)

Lists `.C7S` and `.SLE` files in `sdmc:/switch/C7S-Loader/` and sends the selected
one over USB HID.

- Supports all USB‑deliverable modes: Text, Script, Civ7LDN/chat, SLE.
- **JS Payload** entries redirect to *Civ 7 – Remote JS Loader*; **Artemis
  Payload** entries redirect to *Seedsow – Artemis Loader*.
- If USB isn’t connected, starting a USB send opens the **USB modal**.
- Detail pane previews the payload’s first lines and type tags.
- Start: 5‑second countdown → focus the Switch 2 field.

---

## Live input

Real‑time keyboard/gamepad over USB.

- On‑screen keys and a gamepad surface.
- **Carry Joy‑Cons**: mirror the Switch 1 controller to the Switch 2 (touchscreen
  used for the app UI while carrying).
- Also drivable from the Webapp’s Live input tab.

---

## Webapp

A local HTTP server (default port 6969, changeable in **Menu → Settings**) with a
single minimal browser page:

- **Upload `.C7S`** — drag/drop or browse; only `.C7S` is accepted; saved to
  `/switch/C7S-Loader/`.
- **Update C7S-Loader** — upload a new `c7s-loader.nro`; the app closes and must
  be reopened from hbmenu.
- **Debug** — a button that shows `GET /api/debug`.

The UI tabs (Send/Live/LDN/JS/Status), script list and send controls were
removed; the web page is an uploader only.

### HTTP API

Only these remain:

- `GET /api/debug`
- `POST /api/upload?name=<file.C7S>` (raw body; `.C7S` only)
- `POST /api/update` (raw `.nro` body)

Everything else under `/api/` returns 404.

---

## Civ 7 – LDN Chat Injection

Injects a `Civ7LDN` payload into Civ 7 chat over local wireless.

- Scans for lobbies and lists only real LDN lobbies (Wi‑Fi access points with no
  player slots are filtered out).
- **Y / X**: rescan; **A**: join; then send the loader/payload or a test chat.
- Requires the app in **Applet mode** or over Civ 7 on the Switch 1 (persistent
  “Important” note). LDN needs no router/90DNS.

---

## Civ 7 – Remote JS Loader

Delivers JavaScript to the Civ 7 RemoteJS loader on TCP `:9026`.

1. **Find a loader**: **Y** scans Wi‑Fi and lists consoles; **A** connects the
   selected one; **+** lets you type an IP. Selection is remembered.
2. **Payload list**: `.js` files and `.C7S` `JS Payload` entries.
   - `tpl` (default): template → `window.__tpl`, then run JS (`INSTALL DONE`).
   - `stagechunk`: CivSwitchFS persist (`stageChunk` → `installFromTemplate`).
   - `chain`: one‑shot kaiHEN chain (long timeout, HEN markers).
- Persist asks a two‑press confirmation (“Press Send again to WRITE the Civ 7
  save”). **X/Y** clears the loader and rescans.
- Live status and a 5‑line log tail are shown.

---

## Seedsow – Save Updater

Installs **Alula’s Artemis Launcher** into an existing Seedsow Lua Editor save
(no new save/transfer).

- Fields: **Uploader slot**, **Launcher slot**, **Port**.
- **Launch Server Only** starts the local TCP server for the uploader.
- **INSTALL (review + send)**: writes the generated `.SLE`, starts the server and
  types the uploader over USB. A confirmation names the same‑Wi‑Fi and 90DNS
  requirements and gates the USB send.
- On entry, a popup explains recovery (“Launch Server Only”), the possible hang,
  and that the feature is unstable and only for editor‑only saves.
- USB modal appears when the cable isn’t connected.

---

## Seedsow – Artemis Loader

Pushes `Artemis Payload` scripts to the Seedsow Artemis launcher over Wi‑Fi.

1. **Connect**: **Y** scans the LAN for Artemis servers (`:8080/status` →
   `nora2hax/seedsow`) and lists them; **A** selects one; **+** types an IP
   (validated via `/status`).
2. **Payload list**: `Artemis Payload` `.C7S` files (e.g.
   `Seedsow-KaiHEN-Artemis.C7S`). **A** pushes the selected payload; a
   **Change loader** row returns to the connect stage.
- Progress, current request and a log tail are shown. Payloads replay
  `PUT /save`, `DELETE /delete`, `POST /eval` in order.

---

## USB modal

Any USB feature started without a link shows a dismissible modal (tap anywhere or
**B**) with the cable instructions and live **Connected / Disconnected** status.

---

## Payload preload & updates

- The NRO embeds the shipped payloads and writes any missing ones into
  `sdmc:/switch/C7S-Loader/` on launch; legacy filenames are removed.
- **Menu → Settings** changes the web server port.
- **Menu → About** shows project info.
- Self‑update: point a browser at `POST /api/update` with a new `.nro` (the app
  closes; reopen from hbmenu).

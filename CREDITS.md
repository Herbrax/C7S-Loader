# Credits and thanks

C7S-Loader exists because of a lot of public research and tooling by other
people. Huge thanks to:

## Artemis / Seedsow

- **alula** — [alula/switch-artemis-launcher](https://github.com/alula/switch-artemis-launcher):
  the Seedsow Artemis launcher save this project installs and talks to (the
  launcher UI, HTTP server, `core`/`http`/`inject`/`exploita`, and the recovery
  behaviour). Artemis is the reason a whole half of this app exists.
- **DialingSpoon527** — [DialingSpoon527/seedsow-lua-editor](https://github.com/DialingSpoon527/seedsow-lua-editor):
  the Seedsow Lua Editor and the `artemis-installer` side‑by‑side launcher
  installer, plus the uploader/stage/sidecar design this project is modelled on.
- **Malev0** — [Malev0/seedsow-fs-kaihen](https://github.com/Malev0/seedsow-fs-kaihen):
  the Seedsow FS exploit port and the console‑only (semi‑untethered) kaiHEN chain
  that is pushed as an `Artemis Payload`.
- **rushinz** — [rushinz/seedsow-semi-untethered](https://gitlab.com/rushinz/seedsow-semi-untethered):
  the standalone on‑console Lua port that the console‑only save is built from.
- **ignotusbucius** — [ignotusbucius/seedsow2kaihen](https://github.com/ignotusbucius/seedsow2kaihen)
  (the end‑to‑end guide), and [ignotusbucius/kaihen-switch1-titles](https://github.com/ignotusbucius/kaihen-switch1-titles)
  with kaiHEN PRs [#18](https://github.com/ouncebrew/kaihen/pull/18) and
  [#19](https://github.com/ouncebrew/kaihen/pull/19) for Switch 1‑title arming
  and the on‑console donor.

## Civilization 7 / CivSwitch

- **Gezine** — [Gezine/CivSwitch](https://github.com/Gezine/CivSwitch): the Civ 7
  RemoteJS loader and chat injection technique that the LDN and Remote JS screens
  drive.
- **n0llptr** — [n0llptr/remote_lua_loader](https://github.com/n0llptr/remote_lua_loader).
- **s8n** — [s8n/CivSwitchFS-kaiHEN](https://github.com/s8n/CivSwitchFS-kaiHEN):
  the CivSwitchFS + kaiHEN chain and the persist flow packaged as `JS Payload` modes.
- **ItsNerisma** — [ItsNerisma/CivSwitchFS](https://github.com/ItsNerisma/CivSwitchFS):
  the FS acquisition work this builds on.
- **Slapah** and **Kurumuz** — the ns2jb filesystem port and improved fork used by
  the CivSwitchFS chain.

## kaiHEN / ns2jb

- **ouncebrew** — [ouncebrew/kaihen](https://github.com/ouncebrew/kaihen),
  ounce-devkit, libounce, OunceVK, nx-hbloader, nx-hbmenu.
- **kurumuz** — kaiHEN and the ns2jb fork.
- **pepsipu** — [ns2jb](https://gitlab.com/pepsipu/ns2jb), the original FS exploit
  research.
- **Kurumuz / OunceShell** — [OunceShell](https://github.com/kurumuz/ounceshell).

## Platform and libraries

- **switchbrew / devkitPro** — libnx, toolchain, conventions.
- **GNU libmicrohttpd** — the embedded web server.
- **Dear ImGui** (Omar Cornut) — immediate‑mode UI used by the app.
- **Tristan Grimmer** — Proggy Clean TT font.
- **Proggy / RecurCiv** — the USB composite HID backend.


If you believe a project or person is missing here, open an issue and it will be
added. Each linked project keeps its own licence — see [LICENSES.md](LICENSES.md).

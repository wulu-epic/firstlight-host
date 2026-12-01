# dump/ - Your Game Data Goes Here (and Nowhere Else)

This directory is **gitignored**. Nothing placed here is ever committed,
uploaded, or shipped. That is the project's legal posture and it is
non-negotiable (see `AGENTS.md` hard rules).

## What to drop here

The port targets exactly one build: **one release, one region, base game +
its latest official update**. Wrong update version = broken offsets. We
fingerprint whatever you provide and pin the project to those exact files.

Accepted forms (best first):

1. **Decrypted folder dump** - a folder with `eboot.bin` at its root, plus
   `sce_sys/` (with `param.sfo`) and the game's data files. Put the folder
   itself under `dump/`, e.g. `dump/first-light/`.
2. **`.pkg` / `.fpkg` files** - the base game pkg **and** the latest update
   pkg as separate files. Place both here; `flpkg` unpacks them
   (`flpkg pfs decrypt` + `flpkg pfs extract`).
3. **`.iso` disc image** - single file is fine; not yet supported by the
   tools.

## What we need inside (whatever the container)

- `eboot.bin` - the main executable. Must be **decrypted** (a plain ELF
  parses; `flinspect identify` will tell us if it isn't ready).
- The game's data files / package contents.
- The update's files (same version as the pin we set), extracted
  COMPLETELY: falling back to the base layer for an updated file is a
  silent version mismatch (docs/formats.md; session 28d).

## Provenance requirement

This project's stated requirement is a **legally obtained copy of the game**
- your own disc or purchase. The build fingerprints the files so the port is
tied to a known-good, known-legal base. Where files come from is the user's
responsibility; this repo ships tools only.

## Privacy

Dumps never leave this machine. No tool in this repo uploads, transmits, or
exfiltrates game data. Worklists and fingerprints derived from the dump are
byte offsets and hashes - they go in the repo; the data itself never does.

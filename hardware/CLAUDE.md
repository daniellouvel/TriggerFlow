# CLAUDE.md (hardware/)

Hardware files of the TriggerFlow V3 board (EasyEDA project, fabrication exports, audits, datasheets, simulations). Firmware and PC editor live in `../firmware/` and `../pc-editor/`; see the root `CLAUDE.md`.

## Git rules

- **Commit the `.epro` snapshot (`projet_easyeda/*.epro`, about 9 MB) only at milestones** (a validated board revision, an order sent to the manufacturer). Every commit of a changed `.epro` adds its full size to the history, which cannot be shrunk later without rewriting it. Never commit it for intermediate edits; keep working copies outside the repo or untracked.
- When a new milestone snapshot replaces the old one, name it with the date (`TriggerFlow_V3_valide_YYYY-MM-DD.epro`) and update `README.md` and `docs/ETAT_ACTUEL.md` in the same commit.
- Raw LTspice output (`simulation/*.raw`, `*.db`) is ignored by `hardware/.gitignore`; regenerate it from the `.cir` files.
- The repository is private and keeps manufacturer datasheets in `docs/datasheets/`. Do not make it public without removing them first.
- Never commit credentials, tokens or account exports. EasyEDA project IDs in the docs are identifiers, not secrets.

## Source of truth

- Pinout, I2C addresses and MCP23017 bits: `docs/BROCHAGE.md` (read pin by pin from the EasyEDA schematic). It wins over any other document, including `../docs/03-architecture-materielle.md`.
- Current board status: `docs/ETAT_ACTUEL.md`, then `todo/CORRECTIONS.md` (dated change log). `SESSION.md` is a historical handoff note from 2026-10-29 to 2026-11-04.
- Order files for JLCPCB: `fabrication/2026-11-04/`.

## État de commande et règles de travail

- Commande JLCPCB passée le 05/11/2026 (tag `carte-v3-commandee-2026-11-05`). Fichiers commandés : `fabrication/2026-11-04/`.
- Prochaine étape : tests sur carte à réception, selon `docs/TESTS_PROTOTYPE.md`.
- Ne rien modifier dans `hardware\projet_easyeda\` ni `hardware\fabrication\` sans accord explicite de l'utilisateur.

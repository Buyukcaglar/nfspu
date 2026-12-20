# Licence scope

The MIT licence in `LICENSE` covers this project's own code and documentation: the recompiler and other tools in
`tools/`, the code in `src/`, the build scripts and these documents.

Need for Speed: Porsche Unleashed / Porsche 2000, its data and its program are © Electronic Arts and keep their own
rights. This is an independent project, unaffiliated with Electronic Arts or Verok.

## Verok's patch

This port is translated from **Verok's unofficial patch v1.0.6** for Need for Speed: Porsche Unleashed (`nfs5.exe`,
`nfs5.dll` and their files). Verok is the patch's original author and owner, and keeps every right to it: its
improvements to the game (widescreen, the renderers, the fixes) are Verok's work, and the port's behaviour that
comes from them is credited to Verok. No licence was published with the patch, and this project cannot grant one for
it.

- **This repository** holds none of the patch, none of the game, and no code translated from either. Builders
  make the translation locally from their own copy of the patch (`tools/bake_patch.py`, `tools/lifter/`).
- **The release files** (the Windows program and the PS3 and PS Vita packages) contain the program translated
  from the patch's `nfs5.exe` and `nfs5.dll`, and a table for rebuilding that program's image from the player's
  own copy of those two files. They contain none of the game's data files and none of the patch's files: players
  install both themselves.
- **The MIT licence** covers only this project's own code, which reads the patch and runs it. It grants no rights
  to the patch, to the game, or to code translated from them.

Anyone sharing the patch, or anything made from it, must credit Verok as its author and follow Verok's terms.

## Others

Work of others that this project's own code builds on, and the libraries of the Windows program, are listed in
`THIRD_PARTY_NOTICES.md`. The icon in `assets/` is the owner's artwork; the names and marks shown in it belong to their
owners, and the MIT licence does not cover it.

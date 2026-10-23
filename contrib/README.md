# contrib

Tooling that is useful for working on the formats, but is not part of the
`croctool` build or the installable package.

## `verify.sh`

A corpus harness. It runs the tools over every available fixture and compares
the results with the committed data and the known-good extractions.

Prerequisites:

* `croctool` on `PATH`, or `CROCTOOL=/path/to/croctool`. It must be a build of
  this tree: a released `croctool` on `PATH` is an older, incompatible binary,
  and the harness prints the one it resolved so that is visible in the log
  rather than as a wall of failures;
* optionally, the retail data at `$GDATA` (default `gdata/` in the repository
  root);
* optionally, the extracted trees at `$RESEARCH` (default `result/`, the output
  of `nix build .#legacyPackages.x86_64-linux.research`).

A section whose data is absent is skipped and says so; nothing is read from a
build directory. It writes under `$WORK` (default `cmake-build-work/verify/`)
and does not modify tracked files.

What it checks:

* every map in the committed corpus and in the retail `slus`/`sles`/`slps`
  trees decompiles and round-trips, and the compiled checksum matches the file
  contents;
* the early (versions 4–9) maps that the reader can parse round-trip through
  v21;
* every retail WAD extracts, with no empty files;
* every retail texture converts through BRender;
* the object models burst to OBJ;
* `crocfile build`/`extract` round-trips;
* the 0.12 ISO extraction matches the committed beta012 JSON fixtures;
* retail and early texture pages convert, the RLE16 pages parse, and the
  `MUSIC.BIN`/`MAGMUS.BIN` tables decode.

Expected non-failures: `SWIMCROC.MOD` in the retail object dump is a Saturn-order
model, which the PSX reader rejects, and the texture count is 8,260 PNGs for
8,261 inputs because one retail `.pix` is an IFF ILBM.

## `research/`

The format dossiers and the scripts that produced them live at the top level
in `research/`, beside the specifications in `docs/formats/`.

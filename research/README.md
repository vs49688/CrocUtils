# research

The evidence behind `docs/formats/`. Each directory holds one format's dossier
— what was measured, what was ruled out, and how to reproduce it — beside the
scripts that produced those measurements.

| Directory | Dossier | Scripts |
| --------- | ------- | ------- |
| `map/`    | `map-v4-v9.md`      | `parse_map.py` — the map v4–v9 parser and coverage report |
| `model/`  | `model-texno.md`, `saturn-model.md` | `modparse.py`, `report.py`, `tpage.py` — the texture-slot parse and report, plus the page reader it uses; `satmodel.py` — the big-endian Saturn layout and its differential against the PSX build |
| `music/`  | `music.md`          | — (the decoder is not included; see the dossier) |
| `saturn/` | `saturn-dossier.md`, `saturn-clouds.md` | `saturn.py`, `carve_datwad.py`, `extract_maps.py`, `mapparse.py`, `classify_bins.py`, `wadprobe.py`, `verify_all.py` |
| `tpage/`  | `tpage-dossier.md`  | `tpage.py` — the texture-page reader, including the page/CLUT search |

## Reading the confidence markers

The dossiers grade their own claims:

* **V** — verified against the bytes or against data; the dossier shows the
  measurement.
* **I** — inferred: consistent with the evidence, but nothing has falsified the
  alternatives.
* **N** — not established. A question, not a finding.

The specifications in `docs/formats/` carry only what the code relies on. When
the two disagree, the dossier is the evidence and the specification is the
claim; fix whichever is wrong, and say which.

## Running the scripts

They are research tools, not part of the build.

    nix develop .#research

sets `RESEARCH` to the extracted trees, built by Nix from the pinned images, and
`WORK` to `research/work/` for the scripts' output, and puts this tree's
`croctool` on `PATH`. The scripts read only from `$RESEARCH/<image>/…` and write
only under `$WORK`, which is git-ignored; both variables can be overridden.
Outside the shell, `RESEARCH` defaults to `./result` — the symlink
`nix build '.#legacyPackages.x86_64-linux.research'` leaves behind — and `WORK`
to `research/work`. A script whose trees are missing says so and exits rather
than measuring an empty tree.

Most take a directory or a single file as their first argument; run one with no
arguments for its usage.

## Paths

Paths in the dossiers are relative to the tree the matching disc image
produces. They are `legacyPackages` outputs, because the images cannot be
redistributed:

    nix build '.#legacyPackages.x86_64-linux.research-slus'
    # or -sles, -slps, -beta012, -techdemo, -saturnj, -saturnp

prints the store path, so `slus/out/MUSIC.BIN` in a dossier is
`$(nix build '.#legacyPackages.x86_64-linux.research-slus')/out/MUSIC.BIN`.
`SOURCES.md` has the image hashes and how to add one.

The Saturn numbers were measured from the NTSC-J image, so `saturn/` is
`research-saturnj`.

Artefacts the scripts produce — montages, renders, `verify_all.txt`, the CSVs —
are not data and are not tracked: they land under `research/work/<image>/` (or
`$WORK`), and a dossier path into them means "re-run the script named there".

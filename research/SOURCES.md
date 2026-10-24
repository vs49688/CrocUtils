# Sources

The dossiers are measurements, so each one names the data it was taken from.
This file records that data's provenance.

`nix build '.#legacyPackages.x86_64-linux.research'` rebuilds the extracted
trees from the images below and puts them in the store, so a dossier can be
checked without a local scratch tree. The images are not redistributable, so `research.nix` does not fetch
them: each is a `requireFile` pinned by sha256, and Nix asks for the file by
hash. Add one with

    nix-store --add-fixed sha256 /path/to/croc_psx_slus-00530_ntscu.bin

and the hash below is what proves it is the right image. The trees are
`legacyPackages` outputs, so one is rebuilt with
`nix build '.#legacyPackages.x86_64-linux.research-<name>'` (`slus`, `sles`,
`slps`, `beta012`, `techdemo`, `saturnj`, `saturnp`).

## Disc images

The images are read with `bchunk` (track 1, the data track) and then `7z x`;
see `research.nix`. The CUEs are tracked in `research/cue/` and are byte-identical
to the copies beside the images, so the table below pins the track layout each
tree was built from as well as the image. SHA-1 identifies the image, SHA-256
the CUE.

| Image | SHA-1 | CUE SHA-256 |
| ----- | ----- | ----------- |
| `croc_psx_slus-00530_ntscu.bin` | `8fcc6672c6ce4fe2808273e3df3874b26558c8c2` | `7a83015a3860b4728b7509cc70b1b185b6a1a115f28a112338b843f1aa789332` |
| `croc_psx_sles-00593_pal.bin`  | `5ba099c295d5c5069734b82222a4b98075a3c55a` | `9f516b1e559f0910d24dfcb613bf08c76bd5d24201cc91ed67c8d7d9f997a1c1` |
| `croc_psx_slps-01055_ntscj.bin` | `cb85fd7c725df144eab78fe78a31c8f67df47de0` | `3b8b8bde1c3230a26d1cbd4813f8db838b28b2c1f8a32526e36f3136b1cecc1e` |
| `croc_beta_psx_0_12.bin`       | `69c4e514243f5c326190d8a36539dca0cdf11ca2` | `8016c696a7924f44cd5ba6c5c438d585f14f8ddbab18c85043eb626a1b71b096` |
| `croc_beta_psx_techdemo.bin`   | `1feb55ba93b28ebadfbf429df1f7009b7eebe8ce` | `11182b7ef87d7d86806cafe65e8032804c75dcb75f1196fe41b9279393a5a2f4` |
| `croc_sega_ntscj.bin`          | `9af5385b837be46934ae46cfe18a01b4d012cf65` | `f5358477ddbb375571a6c9eac6f677b3d3834ff1899e154803b5b82a1f99fa6e` |
| `croc_sega_pal.bin`            | `2f02a8bf13ce2c6cc2f9436cc44772491ccc3918` | `e2ba658c7a7d34e3d56d1c5b4180f49c870145b78f993ca5f3652928ac9c757b` |

The PC data the model dossier also uses comes from a retail PC installation;
it is not one of these images.

## Executables

The images carry five distinct `CROC.EXE` builds, so an address read from one
is meaningless in another.

| Image | Size | SHA-1 | PS-X EXE |
| ----- | ---- | ----- | -------- |
| techdemo | 292,864 | `5278e2f20768556c8dbf41cff941fcacd8be0b55` | text `0x80010000+0x47000`, entry `0x8003FD60` |
| 0.12 beta | 342,016 | `2df49e0aeeb895a9ff4b12537102f2db2c72c8b3` | text `0x80010000+0x53000`, entry `0x8004B454` |
| SLUS-00530 | 415,744 | `f1619563ed4e5324d97e9505cc6fc3c17cc803cd` | text `0x80010000+0x65000`, entry `0x8005A590` |
| SLES-00593 | 415,744 | `a4ac13554d7f32357b8dae44ab5ed5a2be8422e7` | same layout |
| SLPS-01055 | 415,744 | `e5543eb57402119cae399b74492da054cc9e075b` | same layout |

Each is a PS-X EXE whose payload begins at file offset `0x800`, so an address
`A` inside the text is file offset `0x800 + (A - 0x80010000)`.

Addresses quoted in `music/music.md` were read from the techdemo build: the
instruction stream at each decodes as described there. The table base they
build, `0x8006D888`, lies past that build's text end (`0x80057000`), so it is
runtime memory and holds nothing in the file. It does fall inside the retail
text, where it holds unrelated data.

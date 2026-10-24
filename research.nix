# research.nix — the data tree the dossiers in ./research were measured from.
#
# The disc images cannot be redistributed, so they are not fetched: each is a
# requireFile pinned by sha256.  Add one to the store once with
#
#   nix-store --add-fixed sha256 /path/to/croc_psx_slus-00530_ntscu.bin
#
# and the hash below is what proves it is the image those measurements were
# taken from.  `nix build .#research` then rebuilds the extracted tree, so the
# dossiers can cite a store path instead of a local scratch directory.
{ lib, stdenvNoCC, requireFile, bchunk, p7zip, libarchive, croctool }:

let
  images = {
    slus = {
      base = "croc_psx_slus-00530_ntscu";
      hash = "sha256-of52dhTzdS2VDBN9h9eQEb3C1nTykiRmMURzFEbAII4=";
    };
    sles = {
      base = "croc_psx_sles-00593_pal";
      hash = "sha256-U+2EBCN6Ak7dirgUWR/IZytnp9eabh8xxE8nJtu1GMw=";
    };
    slps = {
      base = "croc_psx_slps-01055_ntscj";
      hash = "sha256-OVw8r4Lm59iI3/Y1bAd3KYrCAj4Df6vFVuQlorLWvdY=";
    };
    beta012 = {
      base = "croc_beta_psx_0_12";
      hash = "sha256-wAGCwX2ZfSAupaQwXaZVMDyqyiwukLRPA3yUtoYsDwQ=";
    };
    techdemo = {
      base = "croc_beta_psx_techdemo";
      hash = "sha256-GBDEBi0H3cz7hCEjIPJnfqkUqqTFuKCtIbJLHQrLpOU=";
    };
    saturnj = {
      base = "croc_sega_ntscj";
      hash = "sha256-hQrrGu59mQO2ccOnVHlIMWW7QkK7HQHA9iudTq4dw2Y=";
    };
    saturnp = {
      base = "croc_sega_pal";
      hash = "sha256-ehjkVTzWDtZvN9nxuVLIAzMJ1tccvF6XVHVU+wgr9ug=";
    };
  };

  extract = name: spec: stdenvNoCC.mkDerivation(finalAttrs: {
    pname = "crocutils-research-${name}";
    version = "1";

    nativeBuildInputs = [ bchunk p7zip croctool ];

    src = requireFile {
      name = "${spec.base}.bin";
      message = ''
        Please prefetch ${spec.base}.bin into the Nix Store.
          # nix-prefetch-url file://$PWD/ISO/${spec.base}.bin
      '';
      inherit (spec) hash;
    };

    buildCommand = ''
      mkdir -p "$out"

      # The cue ends track 1 at the audio boundary, so this is the data track
      # alone; the audio is written as .cdr and thrown away.
      bchunk ${finalAttrs.src} ${./research/cue}/${spec.base}.cue track
      iso=track01.iso
      test -f "$iso" || { echo "$iso was not produced"; exit 1; }

      # 7z exits 2 when an entry runs past the end of the data track (the
      # TRACK*.DA stubs), so the exit code is not the gate - the extraction is.
      7z x -y -o"$out" "$iso" || true
      test -e "$out/CROCFILE.DIR" || { echo "no CROC directory in the image"; exit 1; }

      if [ -f "$out/CROCFILE.1" ]; then
        dat="$out/CROCFILE.1"
      elif [ -f "$out/CROCFILE.DAT" ]; then
        dat="$out/CROCFILE.DAT"
      else
        dat=""
      fi

      if [ -n "$dat" ]; then
        mkdir -p "$out/out"
        croctool crocfile extract "$out/CROCFILE.DIR" "$dat" "$out/out" >/dev/null
      fi
    '';
  });

  trees = lib.mapAttrs extract images;
in
trees
// {
  all = stdenvNoCC.mkDerivation {
    pname = "crocutils-research";
    version = "1";
    buildCommand = ''
      mkdir -p "$out"
      ${lib.concatStringsSep "\n" (lib.mapAttrsToList (n: d: "ln -s ${d} \"$out/${n}\"") trees)}
    '';
  };
}

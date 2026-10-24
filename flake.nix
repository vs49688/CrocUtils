{
  description = "CrocUtils";

  inputs.nixpkgs.url = github:NixOS/nixpkgs;

  outputs = { self, nixpkgs }: let
    baseVersion = "1.5.1.${self.lastModifiedDate}";
    shortRev    = if (self ? shortRev) then self.shortRev else self.dirtyShortRev;
    isDirty     = self ? dirtyShortRev;

    version = "${baseVersion}-g${shortRev}";
    # version = "1.5.1";

    commitHash = if (self ? rev) then self.rev else self.dirtyRev;

    mkShells = packages: builtins.mapAttrs (k: v: v.overrideAttrs(old: {
      hardeningDisable = [ "all" ];
    })) packages;
  in {
    checks.x86_64-linux = let
      pkgs = nixpkgs.legacyPackages.x86_64-linux;
    in
    {
      format = pkgs.runCommandLocal "fmt-check" {
        nativeBuildInputs = with pkgs; [ clang-tools ];
      } ''
        cd ${./.}
        find libcroc croctool \( -name '*.h' -o -name '*.c' -o -name '*.cpp' -o -name '*.hpp'  \) -print0 | xargs -0 clang-format --dry-run --Werror > $out
      '';
    };

    packages.x86_64-linux = let
      pkgs = nixpkgs.legacyPackages.x86_64-linux;
    in rec {
      crocutils = pkgs.callPackage ./default.nix {
        inherit version commitHash;
      };

      default = crocutils;

      crocutils-musl64 = pkgs.pkgsCross.musl64.pkgsStatic.callPackage ./default.nix {
        inherit version commitHash;
      };

      crocutils-win64 = pkgs.pkgsCross.mingwW64.callPackage ./default.nix {
        inherit version commitHash;
      };

      ci = pkgs.stdenvNoCC.mkDerivation {
        inherit version commitHash;

        pname = "crocutils-ci";

        dontUnpack = true;

        installPhase = ''
          mkdir -p $out

          cp "${crocutils-musl64}/bin/croctool" \
            "$out/croctool-${version}-${crocutils-musl64.stdenv.hostPlatform.system}"
          chmod 0755 "$out/croctool-${version}-${crocutils-musl64.stdenv.hostPlatform.system}"

          cp "${crocutils-win64}/bin/croctool.exe" \
            "$out/croctool-${version}-${crocutils-win64.stdenv.hostPlatform.system}.exe"
          chmod 0755 "$out/croctool-${version}-${crocutils-win64.stdenv.hostPlatform.system}.exe"

          cd "$out" && for i in *; do
            sha256sum -b "$i" > "$i.sha256"
          done
        '';
      };
    };

    packages.x86_64-darwin = let
      pkgs = nixpkgs.legacyPackages.x86_64-darwin;
    in rec {
      crocutils = pkgs.callPackage ./default.nix {
        inherit version commitHash;
      };

      default = crocutils;
    };

    packages.aarch64-darwin = let
      pkgs = nixpkgs.legacyPackages.aarch64-darwin;
    in rec {
      crocutils = pkgs.callPackage ./default.nix {
        inherit version commitHash;
      };

      default = crocutils;
    };

    devShells.x86_64-linux   = mkShells self.packages.x86_64-linux;
    devShells.x86_64-darwin  = mkShells self.packages.x86_64-darwin;
    devShells.aarch64-darwin = mkShells self.packages.x86_64-darwin;
  };
}

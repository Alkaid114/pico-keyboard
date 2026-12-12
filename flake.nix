{
  description = "Raspberry Pi Pico development environment";

  inputs = {
    nixpkgs.url = "https://channels.nixos.org/nixos-unstable/nixexprs.tar.zst";
    flake-utils.url = "github:numtide/flake-utils";
  };

  outputs = { self, nixpkgs, flake-utils }:
    flake-utils.lib.eachDefaultSystem (system:
      let
        pkgs = nixpkgs.legacyPackages.${system};
        local-pico-sdk = pkgs.pico-sdk.override { withSubmodules = true; };
        arm-gcc = pkgs.gcc-arm-embedded;
        llvm = pkgs.llvmPackages_20;
        clangd-wrapper = pkgs.writeShellScriptBin "clangd" ''
          exec env LC_ALL=C ${llvm.clang-tools}/bin/clangd \
            --query-driver=${arm-gcc}/bin/arm-none-eabi-gcc,${arm-gcc}/bin/arm-none-eabi-g++ \
            "$@"
        '';
      in
      {
        devShells.default = pkgs.mkShell {
          buildInputs = with pkgs; [
            cmake
            ninja
            arm-gcc
            picotool
            local-pico-sdk
            openocd-rp2040
            minicom
            python3
            pkg-config
            llvm.clang-tools
            clangd-wrapper
          ];

          shellHook = ''
            export PATH=${clangd-wrapper}/bin:$PATH
            export GCC_ARM_PATH=${pkgs.gcc-arm-embedded}
            export PICO_SDK_PATH=${local-pico-sdk}/lib/pico-sdk
            printf '%s\n' \
              'CompileFlags:' \
              '  CompilationDatabase: build' \
              'QueryDriver:' \
              '  - ${arm-gcc}/bin/arm-none-eabi-gcc' \
              '  - ${arm-gcc}/bin/arm-none-eabi-g++' \
              > .clangd
            echo "Pico SDK environment loaded!"
            echo "PICO_SDK_PATH: $PICO_SDK_PATH"
          '';
        };

        formatter = pkgs.nixfmt;
      });
}

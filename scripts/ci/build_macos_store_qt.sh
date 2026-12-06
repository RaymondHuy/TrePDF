#!/usr/bin/env bash
# Build the universal SDK one module at a time to fit a hosted runner's disk.
set -euo pipefail
prefix=${1:?Pass the absolute SDK install prefix}
[[ "$prefix" = /* ]]
# Qt rejects source and build paths containing symlinks (on macOS /var is one).
mkdir -p "$prefix"
prefix=$(cd -P "$prefix" && pwd -P)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
flags=(-G Ninja -DCMAKE_BUILD_TYPE=Release '-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64'
       "-DCMAKE_INSTALL_PREFIX=$prefix"
       "-DCMAKE_OSX_DEPLOYMENT_TARGET=${MACOS_DEPLOYMENT_TARGET:?}"
       '-DCMAKE_IGNORE_PREFIX_PATH=/opt/homebrew;/usr/local'
       -DQT_BUILD_TESTS=OFF -DQT_BUILD_EXAMPLES=OFF)
while read -r sha module; do
    name="$module-everywhere-src-${STORE_QT_VERSION:?}"
    (
        cd -P "$work"
        curl --fail --location --retry 3 -o source.tar.xz \
            "https://download.qt.io/official_releases/qt/${STORE_QT_VERSION%.*}/$STORE_QT_VERSION/submodules/$name.tar.xz"
        echo "$sha  source.tar.xz" | shasum -a 256 -c -
        tar -xf source.tar.xz
        if [[ "$module" == qtbase ]]; then
            cmake -S "$name" -B build "${flags[@]}" \
                -DFEATURE_appstore_compliant=ON -DFEATURE_pkg_config=OFF \
                -DFEATURE_icu=OFF -DFEATURE_openssl=OFF
        else
            module_flags=("${flags[@]}")
            if [[ "$module" == qttools ]]; then
                module_flags+=(-DFEATURE_qdoc=OFF -DFEATURE_designer=OFF -DFEATURE_assistant=OFF)
            fi
            "$prefix/bin/qt-cmake" -S "$name" -B build "${module_flags[@]}"
        fi
        cmake --build build --parallel 3
        cmake --install build
        rm -rf build "$name" source.tar.xz
    )
done <<'MODULES'
46de0710b594945a5d446ae44354daa386141c6903c53781b2ca547bc62f8f8f qtbase
10e2eb82d3ea0b62ea202c42bddbed099c6fbebcef9f9ed6837f0109b7ecdb05 qttasktree
d86079425ec71eecbb05f4d20623b0a403a7d21a5cfa7efb9734ea3d538d801b qtshadertools
9bdf6fa4b5a2d91c3eaa2edd12263fdff0ae19d0ac25d3c99946cd4189a07123 qtsvg
6d6db328a02ae3bb0b1e6944aeef8dfe44cd6b55ab59b1708bbf0400f5759cb5 qtdeclarative
2759929c7abbc5376120394d1ccac1abbb816bc2791b34ece6c1412d323e6213 qtimageformats
524ca79ee653fa36d4644ce66a5c0825930ee2550ff1d0987e703a66fd6c61ec qttools
MODULES
grep -Eq '^QT\.global\.enabled_features =.* appstore-compliant( |$)' "$prefix/mkspecs/qconfig.pri"

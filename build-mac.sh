#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

clang++ -std=c++20 -O2 tests.cpp -o "$work/tests"
"$work/tests"
curl -fsSL --retry 3 https://www.foobar2000.org/downloads/SDK-2026-12-03.7z -o "$work/sdk.7z"
echo "76c028ca824ef3ffd8f1339ea98c9cceebfce7f47aa5416ae0cdee7277e26150  $work/sdk.7z" | shasum -a 256 -c -
if command -v 7zz >/dev/null; then
    7zz x -y "-o$work" "$work/sdk.7z" >/dev/null
else
    tar -xf "$work/sdk.7z" -C "$work"
fi
sample="$work/foobar2000/foo_sample"
cp component.cpp "$sample/main.cpp"
cp infinite.h audio.h "$sample/"
# Keep the SDK workspace and library dependencies. Only compile this component's source.
python3 - "$sample" <<'PY'
from pathlib import Path
import sys
root = Path(sys.argv[1])
project = root / 'foo_sample.xcodeproj/project.pbxproj'
lines = project.read_text().splitlines()
lines = [x for x in lines if not (x.strip().endswith('*/,') and
    (' in Resources */' in x or (' in Sources */' in x and ' main.cpp in Sources */' not in x)))]
text = '\n'.join(lines).replace('com.foobar2000.foo-sample','io.github.spacesyt.foo-infinite')
text = text.replace('PRODUCT_NAME = "$(TARGET_NAME)"','PRODUCT_NAME = foo_infinite')
text = text.replace('foo_sample.component','foo_infinite.component')
project.write_text(text+'\n')
(root/'stdafx.h').write_text('#pragma once\n')
(root/'foobar2000-mac-class-suffix.h').write_text('#define FOOBAR2000_MAC_CLASS_SUFFIX _foo_infinite\n')
scheme = root / 'foo_sample.xcodeproj/xcshareddata/xcschemes/foo_sample.xcscheme'
scheme.write_text(scheme.read_text().replace('foo_sample.component','foo_infinite.component'))
PY
xcodebuild -quiet -workspace "$sample/foo_sample.xcworkspace" -scheme foo_sample \
    -configuration Release -derivedDataPath "$work/derived" -destination 'generic/platform=macOS' \
    ARCHS="arm64 x86_64" ONLY_ACTIVE_ARCH=NO CODE_SIGNING_ALLOWED=NO build
mkdir "$work/mac"
cp -R "$work/derived/Build/Products/Release/foo_infinite.component" "$work/mac/"
bundle="$work/mac/foo_infinite.component"
binary="$bundle/Contents/MacOS/foo_infinite"
lipo -archs "$binary"
lipo "$binary" -verify_arch arm64 x86_64
nm -gU "$binary" | grep '_foobar2000_get_interface'
codesign -s - --force "$bundle"
codesign --verify --strict "$bundle"
out="$PWD/build/foo_infinite-mac.fb2k-component"
(cd "$work" && zip -qr "$work/mac.zip" mac)
mv "$work/mac.zip" "$out"

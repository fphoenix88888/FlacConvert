#!/usr/bin/env bash
set -euo pipefail

if (( $# < 2 || $# > 3 )); then
    echo "Usage: $0 BUILD_DIR OUTPUT_DIR [FFMPEG_BUNDLE_DIR]" >&2
    exit 2
fi
source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
build_dir=$1
output_dir=$2
ffmpeg_dir=
variant=external
if (( $# == 3 )); then
    ffmpeg_dir=$(cd -- "$3" && pwd)
    variant=bundled
fi
mkdir -p -- "$output_dir"
output_dir=$(cd -- "$output_dir" && pwd)
work_dir=$(mktemp -d)
trap 'rm -rf -- "$work_dir"' EXIT
app_dir=$work_dir/FlacConvert.AppDir
app_id=io.github.fphoenix88888.FlacConvert

cmake -S "$source_dir" -B "$build_dir" -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/usr -DBUILD_GUI=ON -DFFMPEG_BUNDLE_DIR="$ffmpeg_dir"
cmake --build "$build_dir" --config Release
DESTDIR="$app_dir" cmake --install "$build_dir" --config Release

export OUTPUT="$output_dir/FlacConvert-$(uname -m)-$variant.AppImage"
export QMAKE="${QMAKE:-qmake6}"
"${LINUXDEPLOY:-linuxdeploy}" --appdir "$app_dir" \
    --executable "$app_dir/usr/bin/flac-convert" \
    --executable "$app_dir/usr/bin/flac-convert-gui" \
    --desktop-file "$app_dir/usr/share/applications/$app_id.desktop" \
    --icon-file "$app_dir/usr/share/icons/hicolor/scalable/apps/$app_id.svg" \
    --plugin qt --output appimage

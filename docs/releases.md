# 發行封裝

GitHub Releases 的原始碼與手動下載包使用同一個版本標籤。各平台應在主機原生環境建置。封裝前可用 `FFMPEG_BUNDLE_DIR` 指定完整的 FFmpeg 發行目錄，目錄根層須有 `ffmpeg` 和 `ffprobe`（Windows 須有 `.exe`）、各自需要的執行階段檔案與再散佈材料。外部版留空並使用系統安裝的 FFmpeg。

| 平台 | 安裝格式 | 免安裝格式 |
| --- | --- | --- |
| Windows | NSIS `.exe` | ZIP |
| macOS | Installer `.pkg` | DMG |
| Linux | RPM、DEB、Flatpak、AUR | AppImage、TGZ |

## Windows NSIS／ZIP

用 Windows 原生的 Qt、KWidgetsAddons 和 NSIS 建置。Qt 的 CMake 部署腳本會隨 GUI 安裝 Qt 執行階段元件。發行前在乾淨機器確認第三方 DLL 與 MSVC 所需的執行階段元件能載入。

```sh
cmake -S . -B build-external -DCMAKE_BUILD_TYPE=Release
cmake --build build-external --config Release
cpack --config build-external/CPackConfig.cmake -C Release -G "NSIS;ZIP"
```

自帶版請改用獨立的建置目錄，並加上 `-DFFMPEG_BUNDLE_DIR=/absolute/path/to/ffmpeg-distribution`。

## macOS PKG／DMG

用 Xcode command line tools、對應架構的 Qt 與 KDE Frameworks 建置。CPack 的 `productbuild` 產出原生 Installer 套件，`DragNDrop` 產出 DMG。桌面程式為 `FlacConvert.app`。自帶版的 GUI 套件內含自己的 FFmpeg。外部版 GUI 可使用 PATH 可見的 FFmpeg，或從啟動程式所在目錄讀取。要同時使用命令列工具，應保留 DMG 中的 `bin` 和 `lib` 與 App 的相對位置。

```sh
cmake -S . -B build-macos -DCMAKE_BUILD_TYPE=Release
cmake --build build-macos --config Release
cpack --config build-macos/CPackConfig.cmake -C Release -G "productbuild;DragNDrop"
```

公開發佈前，請依 Apple 的 Developer ID 流程簽署 App、內含的工具與安裝包，完成公證後再測試從網路下載的產物。

## Linux DEB、RPM 和 TGZ

在 Debian 系發行版使用 `dpkg-deb`／`dpkg-shlibdeps`，在 RPM 系發行版使用 `rpmbuild`。CMake 偵測到 `rpmbuild` 時會將 RPM 加入 CPack 預設格式，因此在各原生建置環境可明確指定生成器。

```sh
cmake -S . -B build-linux -DCMAKE_BUILD_TYPE=Release
cmake --build build-linux --config Release
cpack --config build-linux/CPackConfig.cmake -G DEB
cpack --config build-linux/CPackConfig.cmake -G RPM
cpack --config build-linux/CPackConfig.cmake -G TGZ
```

在另外一個建置目錄加上 `FFMPEG_BUNDLE_DIR`，可產出自帶版。自帶的工具安裝在本專案專用目錄。TGZ 使用系統提供的 Qt 與 KDE 執行階段。

## Linux AppImage

在支援範圍中較舊的 Linux 建置環境執行，並備妥 linuxdeploy、linuxdeploy-plugin-qt 和 Qt 6 的 qmake。Qt 外掛會部署桌面程式所需的 Qt 元件。命令列執行檔也會納入映像。自帶版可用第三個參數指定 FFmpeg 發行目錄。

```sh
packaging/linux/build-appimage.sh build-appimage dist
packaging/linux/build-appimage.sh build-appimage-bundled dist /path/to/ffmpeg-distribution
```

## Linux Flatpak

本地 manifest 以 KDE Platform 6.10 建置，並將選定的 FFmpeg 發行目錄收入沙箱。先把該目錄放在 `packaging/linux/ffmpeg-distribution`。裡面的二進位檔須可在對應架構的 KDE runtime 執行。檔案存取範圍涵蓋家目錄，讓程式能在來源旁建立輸出。命令列入口可用 `flatpak run --command=flac-convert io.github.fphoenix88888.FlacConvert`。外部版可用下面的命令移除自帶 FFmpeg 的來源及 CMake 參數。安裝後，以 `flatpak override --user --env=FLAC_CONVERT_FFMPEG_DIR="$HOME/path/to/ffmpeg" io.github.fphoenix88888.FlacConvert` 指定家目錄中與 KDE runtime 相容的 FFmpeg 發行目錄。

```sh
flatpak-builder --force-clean --repo=flatpak-repo /tmp/flac-flatpak-build \
    packaging/linux/io.github.fphoenix88888.FlacConvert.yml
flatpak build-bundle flatpak-repo FlacConvert-bundled.flatpak io.github.fphoenix88888.FlacConvert

manifest=packaging/linux/io.github.fphoenix88888.FlacConvert
sed '/- -DFFMPEG_BUNDLE_DIR=/d; /      - type: dir/{N; /path: ffmpeg-distribution/{N; d;}; P; D;}' \
    "$manifest.yml" > "$manifest.external.yml"
flatpak-builder --force-clean --repo=flatpak-repo-external /tmp/flac-flatpak-external \
    "$manifest.external.yml"
flatpak build-bundle flatpak-repo-external FlacConvert-external.flatpak io.github.fphoenix88888.FlacConvert
```

## Linux AUR

AUR 採用來源版 `PKGBUILD`，由 Arch 套件依賴提供 FFmpeg。GitHub repository 與 `v0.1.0` 標籤可用後，將 `PKGBUILD` 複製到 AUR 工作目錄。用 `updpkgsums` 取得來源封存檔的驗證值，再執行 `makepkg --syncdeps`，最後以 `makepkg --printsrcinfo > .SRCINFO` 產生發佈用資訊。若正式 repository 名稱與預設名稱不同，先更新 `PKGBUILD` 的 `url` 與封存檔路徑。

# FlacConvert

FlacConvert 使用 FFmpeg 將音訊轉為 FLAC。桌面介面採用 Qt Widgets 與 KDE Frameworks，命令列與桌面介面共用轉換核心及自訂設定檔。

## 編譯

需要 CMake 3.24、C++17、Qt 6。桌面介面另外需要 KDE Frameworks 6 的 KWidgetsAddons，以及 Qt Widgets 和 Qt Concurrent。執行時須能在發行包的 FFmpeg 專用目錄、程式所在目錄或 `PATH` 找到同一套 FFmpeg 的 `ffmpeg` 與 `ffprobe`。

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
cmake --install build --config Release --prefix stage
```

只編譯 CLI 時，設定 `-DBUILD_GUI=OFF`。發行組合和封裝方式見 [發行文件](docs/releases.md)。

## 轉換與設定檔

桌面程式可一次加入多個檔案，選擇轉換設定檔，並在轉換前查閱來源 metadata。從「管理設定檔」可修改自訂設定檔，也可用內建設定檔作為範本，填入新名稱後儲存。

```sh
flac-convert convert "track.m4a" "live.flac" --json
flac-convert inspect "track.m4a"
flac-convert inspect "track.m4a" --export "track.metadata.json"
flac-convert profiles
flac-convert profile-set archival 96000 24 8
flac-convert convert "track.wav" --profile archival --conflict rename
flac-convert profile-remove archival
```

| 內建設定檔 | 取樣率 | 位元深度 | 壓縮等級 |
| --- | ---: | ---: | ---: |
| `hi-res`（預設） | 192 kHz | 24-bit | 5 |
| `source` | 來源 | FFmpeg 自動選擇 | 5 |
| `cd` | 44.1 kHz | 16-bit | 5 |
| `studio` | 96 kHz | 24-bit | 8 |

升頻至 192 kHz 或增加輸出位元深度會改變輸出規格，來源已遺失的音訊細節無法藉此恢復。自訂設定檔的取樣率和位元深度可設為 `0`，分別代表沿用來源取樣率及由 FFmpeg 自動選擇位元深度。

輸出位於每個來源檔案旁的 `output` 子資料夾。同名時可跳過、另存新檔或覆寫。CLI 可用 `--conflict` 設定批次策略，預設逐一詢問。

## 格式與 metadata

可讀格式取決於所使用的 FFmpeg，通常包括 FLAC、MP3、AAC、ALAC、WAV、AIFF、Ogg Vorbis、Opus、WMA、APE、WavPack 等。程式以 FFmpeg 辨識格式，接受 FLAC 作為輸入。含多條音軌的來源會轉換第一條音軌。

全域標籤和首條音軌的標籤會寫入 FLAC 的 Vorbis comments，嵌入封面則以串流複製。來源容器與音軌的同名欄位若有不同值，優先保留容器值。轉換後會重新掃描標籤及封面，並回報偵測到的差異。容器專屬欄位、多值標籤、自訂二進位資料、章節和額外串流的保留能力取決於來源與 FFmpeg 的讀寫支援。

建議在需要稽核來源 metadata 時勾選 JSON 備份。轉換前會在目標旁寫入 `*.flac.json`，內容為 ffprobe 可讀的來源標籤、串流資訊、章節及節目資訊。若轉換失敗，已寫入的 JSON 仍可查閱。JSON 只包含 ffprobe 揭露的資訊，封面的二進位內容和未被 FFmpeg 解析的原始欄位仍需從原始檔案取得。

CLI 結束碼 `0` 表示處理完成，`1` 表示至少一個操作失敗，`2` 表示用法有誤，`3` 表示已有輸出且偵測到 metadata 差異。

## 授權

原始碼採用 [MIT](LICENSE)。專案 Markdown 文件採用 [CC BY 4.0](docs/CC-BY-4.0.md)。發行包內的第三方元件依各自的授權條款發佈。

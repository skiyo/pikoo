# Pikoo 3.0 RC 2 · 圆板安装指南

[English](quick-install.md) · **简体中文** · [文档目录](README.zh-CN.md)

**适用于微雪 ESP32-S3-AUDIO-Board v1.1，16 MiB Flash、8 MiB 八线 PSRAM。** 本版供测试使用，实机验收尚未完成。建议先用备用板。双眼板和最小板请按[源码构建指南](getting-started.zh-CN.md)操作。

[RC 2 发布页](https://github.com/skiyo/pikoo/releases/tag/v3.0.0-rc.2)提供圆板预编译包、完整源码和 [R6.1 外壳](../hardware/audio-board-enclosure/README.zh-CN.md)。圆板 ZIP 内含 K1 视频通话固件和 USB 工具，不含 Wi-Fi 密码、服务密钥、家庭资料或 Hi Pikoo 唤醒模型。[第三方声明](../THIRD_PARTY.zh-CN.md)

## 1. 校验下载文件

将 `pikoo-waveshare-audio-v1.1-3.0.0-rc.2.zip` 和 `SHA256SUMS` 下载到同一个新目录，在该目录打开 macOS 或 Linux 终端。先核对发布页提供的摘要，校验失败就停止。Linux 可将 `shasum -a 256` 换成 `sha256sum`。

```sh
ZIP=pikoo-waveshare-audio-v1.1-3.0.0-rc.2.zip
grep -F "  $ZIP" SHA256SUMS | shasum -a 256 -c -
unzip "$ZIP" -d pikoo-rc2
cd pikoo-rc2
shasum -a 256 -c SHA256SUMS
```

后续命令都在解压后的目录执行。先安装 Python 3.11。pip 会联网下载 USB 工具依赖，固件已经编译好。

```sh
python3.11 -m venv .venv
. .venv/bin/activate
python -m pip install -r requirements.txt
BOARD=waveshare-audio-v1.1
python tools/device.py upgrade --port /dev/unused --board "$BOARD" --build . --dry-run
```

预检只查看本地文件，无法判断连接的板型、服务账号权限或网络是否可用。

## 2. 写入之前先备份

断电核对[板型与排线](hardware.zh-CN.md)。视频通话需要 OV5640 和能被设备确认的 JD9853 后屏模组。插好 USB 数据线，关闭占用串口的程序，查找设备端口。下文的 `PORT` 都要替换成实际端口名。

```sh
python -m serial.tools.list_ports
umask 077
PRIVATE="$HOME/.config/pikoo/rc2-$(date +%Y%m%d-%H%M%S)"
mkdir -p "$PRIVATE"
```

**已经装过 Pikoo 的设备**先在静音待机下，用与在机固件配套的工具导出家庭数据库，再单独复制 microSD 卡内容。旧固件可能无法读取 SQLite v4 数据。若导出或校验失败，请暂停升级。备份可能包含密钥、网络名称、家庭记忆及曾删除的内容，请勿公开。

新板首装和旧板升级都先执行下面的备份。设备会重启，工具会读取并校验全部 16 MiB Flash。每台设备每次备份都使用新的私有目录。

```sh
python tools/device.py backup --port PORT --board "$BOARD" --backup "$PRIVATE/flash"
```

## 3. 以下三条路径只选一条

### A. 已安装 Pikoo 且采用布局 2

仅用于同一板型、兼容的数据格式及分区。以下操作只写入应用，保留已有配置。工具会核对运行中的板型与分区表。检查未通过时，先停下来排查。

```sh
python tools/device.py upgrade --port PORT --board "$BOARD" --build .
```

### B. 新板首装

先确认板型和硬件修订号。首装将替换引导程序、分区表、应用和语音模型表。工具会验证私有备份与当前芯片一致。分区表为空时，只有整片 Flash 都为空才会放行。请勿为绕过错误而擦除芯片。保持连接，等工具明确报告验证成功。

```sh
python tools/device.py install --port PORT --board "$BOARD" --build . --backup "$PRIVATE/flash" --dry-run
python tools/device.py install --port PORT --board "$BOARD" --build . --backup "$PRIVATE/flash"
```

### C. 旧布局或设备历史不明

暂停写入。只有确认是 Pikoo 布局 1 时，才进行下面的离线预检。保留原始备份，阅读[迁移与恢复](storage.zh-CN.md)。实机迁移验收待完成。整机恢复会覆盖 Flash 上的全部内容，包括备份后新增的数据。

```sh
python tools/device.py migrate-layout --port PORT --board "$BOARD" --build . --backup "$PRIVATE/migration" --dry-run
```

## 4. 配置新设备

复制一份[视频配置示例](../examples/device.video.example.json)，只编辑私有副本。填入自己的 2.4 GHz Wi-Fi、可用 `gpt-live-1.2` 的 Live 凭据，以及能承载媒体连接的 HTTPS CONNECT 代理。示例代理地址仅为占位符。固件按配置中的 OpenAI Live 地址和模型选择视频路径，示例音色为 `marin`。独立推理和搜索可按[服务配置](configuration.zh-CN.md)另行启用。使用第三方服务需遵守相应条款，可能产生费用。

```sh
cp -n examples/device.video.example.json "$PRIVATE/device.json"
```

编辑后先预检。**第二条命令会替换全部设备配置并重启。** 已有设备升级时通常跳过这一步。需要替换时先确认私有文件包含所有要保留的设置。

```sh
python tools/device.py configure --port PORT --board "$BOARD" --config "$PRIVATE/device.json" --dry-run
python tools/device.py configure --port PORT --board "$BOARD" --config "$PRIVATE/device.json"
```

## 5. 先本地检查，再试通话

重启后重新确认端口。正常待机应当熄屏，板型为 `waveshare-audio-v1.1`。使用记忆前查看存储状态。

```sh
python tools/device.py diagnose --port PORT --board "$BOARD" --command status
python tools/device.py diagnose --port PORT --board "$BOARD" --command "memory status"
```

**长按 K1 前**请先把镜头对准不含隐私的物品并告知周围的人。视频通话会向 Live 发送声音和抽样画面，可能产生费用，无需逐帧确认。设备通常每秒检查一次 128 × 96 的画面，静止时会跳过部分重复画面，仍定期发送新的 H.264 图像。本机画面流畅也要单独核对远端接收情况。

- 长按 K1 一秒拨号，听到接通音后即可说话。安静约 1.5 秒时 Pikoo 会请求简短问候。再次长按 K1 挂断。约 20 秒没有交流时会道别。
- 视频通话中短按 K2，将当前画面以 JPEG 存到[已启用并授权的 microSD 卡](files.zh-CN.md)。没有独立的原图上传流程，也不会自动拍照。长按 K2 无动作。
- 待机短按 K3 本地浏览。确认页完整亮起 600 毫秒后重新短按 K1。页面变暗时首次操作只恢复亮度。

遇到异常，按[故障排查](troubleshooting.zh-CN.md)保存脱敏计数。家庭试用前请阅读[隐私控制](../SECURITY.zh-CN.md)、[圆板操作](audio-board.zh-CN.md)和[发布验收范围](release.zh-CN.md)。

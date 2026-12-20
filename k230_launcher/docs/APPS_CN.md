<div align="center" markdown="1">
  <img src="../../.github/LilyGo_logo.png" alt="LilyGo logo" width="100"/>
</div>

<h1 align = "center">🌟 T-Display K230 Launcher 应用使用说明 🌟</h1>

本文档说明 T-Display K230 LVGL launcher 中各个应用的用途和基本用法

## 通用操作

- 主页是可以滚动的应用网格，点击图标进入应用
- 返回方式包括左上角返回按钮、边缘滑动返回，以及启用硬件键盘返回后使用 `Esc` 返回
- 边缘滑动返回默认启用，从屏幕左边缘或右边缘向内滑动即可返回上一页屏幕旋转后，以当前可见显示方向的左右边缘为准
- 屏幕方向、字体大小、页面切换动画、亮度、自动息屏时间在 `设置` > `显示` 中配置
- 语言在 `设置` > `语言` 中配置,默认出厂为英语,默认配置为(中文,英语,日语三种语言)
- 音频输出和默认音量在 `设置` > `音频` 中配置,如果检测到AHT20则默认设定为I2S输出
- 收到消息的通知音效在 `设置` > `通知` 中配置
- 如果接入键盘底板，可以使用硬件键盘输入，并按设置关闭软键盘

## 默认存储目录

launcher 会在目标 rootfs 中创建以下目录：

| 目录 | 用途 |
| --- | --- |
| `/root/music` | 本地音乐播放器 |
| `/root/videos` | 视频播放器 |
| `/root/nes` | NES ROM 浏览 |
| `/root/gameboy` | Game Boy / Game Boy Color ROM 浏览及 `.sav` 存档 |
| `/root/photos` | 相机拍照和图库 |
| `/root/screenshots` | 截图文件 |
| `/root/qrcode` | 二维码扫描结果 |
| `/root/recordings` | 录音文件 |
| `/root/lorawan` | LoRaWAN 配置文件 |
| `/root/meshtastic` | Meshtastic 频道、profile 和缓存文件 |
| `/root/notification` | 通知音效文件 |
| `/root/nrf52840/firmware` | nRF52840 DFU 应用升级包 |
| `/root/nrf9151` | 通过 MTP 导出的 nRF9151 nRF Cloud attestation token |
| `/root/maps` | Meshtastic 地图页面使用的可选离线地图瓦片 |
| `/root/picoclaw` | PicoClaw 运行时、配置和工作区 |
| `/tmp/k230_adsb.log`、`/tmp/k230_adsb.log.1` | ADS-B 接收调试日志，记录原始帧、RSSI、CRC/解码结果和错误；单文件达到 2 MiB 后轮转 |

需要从电脑管理这些文件时，可以打开 `MTP` 应用，将文件目录通过 USB 暴露给电脑
离线地图瓦片下载和安装方式请看 [MAPS_CN.md](MAPS_CN.md)

## 应用列表

| 应用 | 功能 | 基本用法 |
| --- | --- | --- |
| `Camera` / 相机 | 实时摄像头预览、拍照、照片预览，并在模型文件存在时支持人脸框选显示 | 如果 `RTSP` 正在推流，需要先停止 RTSP点击快门保存照片到 `/root/photos`使用水平/垂直翻转按钮调整预览方向点击缩略图进入照片浏览 |
| `QR Scan` / 二维码 | 使用摄像头扫描普通二维码，并显示识别结果 | 打开后自动开始扫描。识别成功后可点击保存，结果写入 `/root/qrcode/last.txt`，可通过 MTP 导出。RTSP 正在推流时需要先停止 RTSP |
| `Music` / 音乐 | 播放 `/root/music` 中的本地音乐，支持专辑封面、播放列表、进度条、音量、循环和随机 | 从播放列表选择歌曲后，使用上一曲、播放/暂停、下一曲、循环和随机按钮控制播放退出应用后可以继续播放 |
| `Video` / 视频 | 以缩略图方式浏览 `/root/videos` 中的视频，并按比例全屏播放 | 点击缩略图开始播放播放时左右滑动切换上一个或下一个视频声音输出跟随系统音频输出设置 |
| `Radio` / 网络电台 | 播放网络电台和自定义音频流地址 | 选择预设电台或输入自定义 URL，然后使用播放/暂停和音量控制需要先连接网络 |
| `Record` / 录音 | 使用板载麦克风录音，列出录音文件，支持播放和删除 | 点击录音按钮开始或停止录音进入录音列表后可以播放或删除 `/root/recordings` 中的录音 |
| `Mic FFT` / 麦克风频谱 | 实时显示麦克风频谱和输入电平信息 | 用于快速检查麦克风是否工作，也可以调整显示增益方便观察弱信号 |
| `LoRa` | 控制 SX1262 或 LR2021，支持基于 profile 的射频测试、监听、自动发送、连续载波发射等模式 | 选择或编辑 profile 后选择工作模式连续载波发射只建议工程射频测试使用，不建议普通用户日常使用，并且必须确认已经连接合适天线 |
| `ADS-B` | 检测到 LR2021 时被动接收并解码 1090 MHz ADS-B Extended Squitter，显示 ICAO 地址、呼号、高度、速度、航迹、RSSI、原始帧和最近捕获时间；有 nRF9151 GNSS 定位时增加 100 km 雷达视图、相对距离、方位和短时轨迹 | 默认附带的 868/915MHz 天线也可以接收 1090MHz 航空器广播；如果需要更好的灵敏度和接收距离，可以更换专门调谐到 1090MHz 的天线。进入页面后自动监听；每张航空器卡片首行显示最近一次有效帧是多久以前捕获的。连接 nRF9151 并取得 GNSS fix 后，雷达面板以设备为中心显示有 CPR 坐标的飞机；没有 GNSS 时仍可使用列表模式。右上角按钮可停止或重新开始，刷新按钮清空本次目标和轨迹。调试日志写入 `/tmp/k230_adsb.log`，可通过 SSH 导出。此功能仅用于接收，不会发送 ADS-B，也不会向外发射任何 1090MHz 干扰信号 |
| `RF Explorer` / 射频观察 | 使用 SX1262 或 LR2021 做接收 RSSI 扫频，以 SDR 风格瀑布图连续显示，并提供峰值、噪声底和 CSV 导出 | 选择 433/868/915 MHz 或 2.4 GHz profile 后进入页面即自动扫描。扫描期间可点击 `Stop` 暂停，使用 `Export CSV` 写入 `/root/rf_explorer`。结果受无线芯片 RSSI、带宽、扫频速度和频率误差限制，不是校准频谱仪，也不会自动发射 |
| `Meshtastic` | Beta 应用，控制独立 `k230_meshtastic_probe` daemon，提供 Meshtastic 风格 LoRa mesh 文字、仅限 LR2021 的 K230 设备间语音/图片传输、节点缓存、地图、频道配置档和 profile 设置。SX1262 版本仅支持基础文字 mesh 消息 | 进入应用后 daemon 自动启动。通过设置图标配置 region、preset、channel、PSK、TX power、node/from/to/hop/ACK。在消息输入框直接输入并发送；LR2021 版本可按住语音按钮录制语音，节点页面可查看节点缓存。通过 `Channel` 可以保存/加载 K230 频道配置档、保存官方 Meshtastic 频道 URL，也可以手动输入 URL 导入频道。摄像头二维码扫描仍属于实验功能，推荐使用 URL 导入。收到新消息时会播放 `设置` > `通知` 中选择的音效。离线地图瓦片从 `/root/maps` 读取，详见 [MAPS_CN.md](MAPS_CN.md) |
| `LoRaWAN` | 管理 LoRaWAN profile，并通过 LoRa 模块运行 OTAA 入网和发送测试 | 加载已有 profile，或新建/编辑 profile应用会检查密钥长度配置保存后才能运行，可按需开启模拟温度数据上传 |
| `NES` | 从 `/root/nes` 加载 `.nes` ROM，并支持触摸按键和硬件键盘控制 | 镜像默认不内置 NES ROM请自行将 ROM 文件放入 `/root/nes`，再从列表选择 ROM键盘控制：方向键或 `W/A/S/D` 为方向，`Enter` 为 Start，`Space` 或 `Shift` 为 Select，`U/I/O` 为 A，`H/J/K` 为 B，`Esc` 停止游戏或返回 ROM 列表 |
| `Game Boy` | 从 `/root/gameboy` 加载 `.gb` 和 `.gbc` ROM，并通过 SameBoy 核心运行 | 镜像默认不内置 ROM。电池存档和 RTC 数据以同名 `.sav` 文件保存在 ROM 旁边。键盘控制：方向键或 `W/A/S/D` 为方向，`Enter` 或 `Space` 为 Start，`U/I/O` 为 A/B/Select，`Esc` 停止游戏或返回 ROM 列表 |
| `数字手势` | 运行实时数字手势相机，进入页面即自动持续检测手部，通过 KPU 定位 21 个关键点，右侧显示实时标注画面，左侧用大号数字显示结果 | 打开 `数字手势` 后直接将一只手完整放入右侧画面，无需点击按钮。支持拳头 `0`、一根手指 `1`、胜利手势 `2`、三根手指 `3`、四根手指 `4`、张开手掌 `5`、拇指和小指伸出 `6`。离开页面会停止识别并释放摄像头。如果相机、二维码或 RTSP 正在使用摄像头，请先关闭它们 |
| `石头剪刀布` | 持续识别石头、剪刀、布手势，左侧只显示对应的大号图标，右侧显示实时标注画面 | 打开应用后直接保持拳头（石头）、张开手掌（布）或 V 手势（剪刀），无需点击按钮；离开页面会停止识别并释放摄像头 |
| `Xiaozhi` / 小智 | 面向兼容小智协议 WebSocket 服务的语音助手客户端，支持官方 6 位验证码绑定、唤醒词入口、按住说话、硬件 MIC 键、聊天气泡记录、全屏机器人表情模式和会话自动恢复 | 首次使用时在 xiaozhi.me 控制台点击添加设备，然后在 K230 小智页面发送第一条语音消息，服务端会在设备上返回 6 位绑定验证码，将验证码输入网页即可。绑定成功后会自动保存服务器地址和令牌。可以说出唤醒词 `xiaozhi`、按住 `PTT`，或按下硬件 MIC 键开始说话。点击 `Face` 进入全屏机器人表情，点击 `New chat` 清空当前对话。小智只会在应用打开期间占用麦克风 |
| `PicoClaw` | PicoClaw 轻量 Agent 聊天入口，支持 OpenAI 兼容模型 profile、保存 API 密钥、发送文本问题，并支持微信扫码登录 | 先连接网络，进入 PicoClaw 设置页选择模型 profile 并填写 API 密钥，或者通过 SSH 命令快速写入 profile，然后回到聊天界面直接输入发送。需要微信接入时，在设置页点击 `微信登录`，用手机微信扫描屏幕二维码完成登录 |
| `RTSP` | 开启或停止摄像头 RTSP 推流，并显示推流地址 | 开启后，在同一网络的电脑上打开界面显示的 URL使用相机前需要先关闭 RTSP |
| `Wi-Fi` | 扫描 Wi-Fi、保存密码、连接网络和自动回连 | 打开 Wi-Fi，点击网络名称，输入不少于 8 位的密码，等待连接结果 |
| `Bluetooth` / 蓝牙 | 管理 BLE 行为。`Meshtastic` 模式会将 nRF52840 BLE 链路保留给 Meshtastic 手机 App 连接；`Custom BLE` 模式会关闭 Meshtastic 对 BLE 的占用，并允许普通 BLE 扫描、连接和 GATT 查看。两种模式互斥，不能同时使用 | 打开蓝牙后选择需要的模式。在 `Custom BLE` 模式下点击设备名称即可连接并查看 GATT 信息；需要 Meshtastic 手机 App 连接 K230 时请选择 `Meshtastic` 模式 |
| `nRF DFU` | 通过 K230 的 UART 给板载 nRF52840 更新 AT 固件 | 先打开 `MTP`，将 K230 nRF52840 AT 应用升级包复制为 `/root/nrf52840/firmware/firmware.zip`，回到 `nRF DFU` 后点击 `升级`。应用会在写入前检查当前 AT 版本和升级包版本，非 K230 包和相同版本都会拒绝升级。升级过程中界面会锁定并显示进度，不要断电。失败时查看 `/tmp/k230_nrf52840_dfu_ui.log` |
| `MTP` | 开启 USB MTP 文件管理 | 点击开启后，通过 USB 连接电脑，管理照片、截图、音乐、视频、ROM 等文件 |
| `Gallery` / 图库 | 以缩略图浏览照片，并全屏查看 | 点击缩略图查看照片，左右滑动切换上一张或下一张 |
| `Screenshot` / 截图 | 将当前屏幕保存为 PNG 文件到 `/root/screenshots` | 点击主页 Screenshot 图标、按默认 `F7` 热键，或在硬件键盘上按 `FN + LILYGO`。文件可通过 MTP 导出 |
| `Terminal` / 终端 | 在设备上提供可交互终端，带常用特殊按键和持久化字体大小调节 | 使用软键盘或硬件键盘输入命令，终端显示区域会随字体大小调整 |
| `I2S Test` | 输出测试音频，用于测试内部音频或 MAX98357A 外部 I2S 功放 | 先在 `设置` > `音频` 里选择输出，再运行测试音 |
| `I2C Scan` | 异步扫描可用 I2C 总线，并高亮显示检测到的 7-bit 地址 | 用于检查 AHT20、BQ25896、BQ27220、XL9555、TCA8418 等设备是否在线 |
| `Battery` / 电池 | 显示电池电量计、充电器、电压、电流、容量等信息 | 打开页面查看电池和充电状态支持的充电配置在设置页中提供 |
| `Keyboard` / 键盘 | 测试 TCA8418 键盘矩阵、中断、键值映射和键盘背光 | 按下硬件按键后，界面上对应按键会点亮可在本页或设置中调节键盘背光 |
| `Hotkeys` / 热键 | 打开 F1-F11 硬件功能键快捷动作编辑器 | 点击某个功能键，选择需要绑定的动作后返回。默认值：F1 主页，F2 设置，F3/F4 键盘背光减小/增加，F5/F6 音量减小/增加，F7 截图，F8 终端，F9 Meshtastic，F10/F11 屏幕亮度减小/增加。热键设置会持久化保存 |
| `LED Test` | 控制 XL9555 扩展 IO 上的 LED | 在页面中切换 LED 状态板载 LED 为低电平点亮时，界面会按对应逻辑控制 |
| `Cellular` / 蜂窝 | 测试 nRF9151 串口链路、SIM 卡、LTE 状态、GNSS、HTTP/HTTPS、MQTT、NMEA 输出、卫星 C/N0 柱状图和 application XDFU 升级 | 直接在 `nRF9151 Cellular` 首页点击 `nRF Cloud` 卡片进入引导，或点击 `nRF9151 update` 卡片检查通过 MTP 复制到 `/root/nrf9151/firmware` 的签名包。升级卡展示 product、hardware、version、counter、SHA-256 和 key ID，通过 `ui_nrf9151_manager` 获取 `/dev/ttyS3` UART lock，升级期间锁定导航，依次显示发现、校验、传输、应用、重启和健康确认阶段，支持取消并显示 MCUboot 健康检查/回退结果。`DEVELOPMENT_ONLY` 包在设备界面中始终拒绝。主机/模拟测试可按 XDFU 文档使用 dry-run 工具检查此类包。引导会读取设备 token，保存到 `/root/nrf9151/attestation_token.txt`，可通过 MTP 拷贝后执行 provisioning；点击返回即可回到蜂窝首页。设备完成配对后会自动使用 nRF Cloud A-GNSS，未配对或云连接失败时自动回退到普通 GNSS，不再需要单独的 A-GNSS 开关。HTTPS 与 MQTT TLS/mTLS 需要 modem 内已经写入可用的 `sec_tag` 凭据 |
| `USB Modem` | USB modem 检测和连接状态调试页面 | 当前仅用于工程调试和状态观察，还没有完整的用户拨号和数据连接流程 |
| `Settings` / 设置 | 汇总网络、显示、语言、时间、音频、键盘、传感器和系统设置 | 进入对应分类后修改设置多数用户设置会持久化保存 |
| `System` / 系统 | 显示内存、CPU、温度、显示、网络等系统信息 | 用于快速查看运行状态 |
| `Display` / 显示 | 调节亮度、方向、字体大小、页面动画和自动息屏时间 | 选择需要的显示行为自动息屏时如果检测到键盘，也会同步关闭键盘背光 |
| `Screen Test` / 屏幕测试 | 显示纯色和测试图案，用于检查颜色和坏点 | 切换不同颜色和图案，观察屏幕显示是否正常 |
| `HDMI` | 显示 HDMI 状态，并控制可选 HDMI 启动/测试路径 | 仅在连接对应 HDMI 硬件时使用默认 launcher 显示目标仍然是 AMOLED |
| `Touch` / 触摸 | 显示触摸点和触摸轨迹 | 用一个或多个手指触摸屏幕，检查触摸上报是否正常 |
| `Motion` / 动画测试 | 运行简单动画，用于观察显示刷新和 UI 流畅度 | 打开后观察动画稳定性和 LVGL 帧率显示 |
| `About` / 关于 | 显示板卡、软件和构建信息 | 用于确认当前安装的 launcher/BSP 镜像版本 |
| `Reboot` / 重启 | 确认后重启设备 | 需要软件重启时使用 |

> [!IMPORTANT]
> LR2021 LILYGO 2.4GHz HF profile 默认限制为 4dBm。LR2021 868/915MHz
> 硬件使用 DPX205850DT-4055A1 双工器，不使用 MXD8721 RF switch；
> DIO8/DIO10 RF switch 控制仅适用于 433MHz LR2021 版本。

## LoRaWAN Profile 配置方法

`LoRaWAN` 应用将 profile 文件保存在 `/root/lorawan` 目录

1. 打开 `LoRaWAN`
2. 点击 `New` 新建 profile，或点击 `Load` 选择已有 `*.json` profile
3. 在 `Region` 区域选择和 LoRaWAN 网络匹配的区域当前支持 `EU868`、`US915`、`AU915`、`EU433`、`CN470`、`AS923`、`AS923_2`、`AS923_3`、`AS923_4`、`KR920`、`IN865`
4. 填写 `JoinEUI`、`DevEUI`、`AppKey`、`NwkKey`
5. `JoinEUI` 和 `DevEUI` 必须是 16 个十六进制字符`AppKey` 和 `NwkKey` 必须是 32 个十六进制字符
6. 如果当前区域或网络服务器需要，设置 `Sub-band`；不需要时使用 `0`
7. 设置 `Interval`，单位是秒应用会强制最小值为 60 秒
8. 设置 `FPort`，范围是 `1` 到 `223`
9. 只有网络需要 confirmed frame 时才开启 `Confirmed uplink`需要网络自适应速率时开启 `ADR`
10. 如果只想测试上行数据，可以开启模拟温度上传，应用会生成温度 payload
11. 点击 `Save profile`，输入或接受默认文件名，例如 `lora_wan_0.json`，然后返回 LoRaWAN 首页
12. 点击 `Run` 后，应用会准备 LoRa 模块，通过 OTAA 入网，并使用保存的 profile 发送 payload

运行前必须先保存 profile如果存在未保存更改，或者密钥长度不正确，应用会拒绝运行

## PicoClaw Profile 快速配置

可以通过 SSH 在设备上快速新增或更新 profile：

```sh
/root/app/k230_phone_ui/k230_picoclaw_ctl.sh profile-add \
  deepseek-chat \
  deepseek/deepseek-chat \
  https://api.deepseek.com/v1 \
  'sk-xxxx' \
  'DeepSeek Chat'
```

命令参数依次是 `MODEL_NAME`、`MODEL_ID`、`API_BASE`、`API_KEY` 和可选的显示名称。
如果已有相同 `MODEL_NAME + MODEL_ID + API_BASE` 的 profile，会直接更新它；否则会
创建新 profile。命令执行后会自动设为当前 profile。

常用辅助命令：

```sh
/root/app/k230_phone_ui/k230_picoclaw_ctl.sh profile-list
/root/app/k230_phone_ui/k230_picoclaw_ctl.sh status
/root/app/k230_phone_ui/k230_picoclaw_ctl.sh profile-use 0
```

检查预期：

- `profile-list` 中当前 profile 左侧会显示 `*`
- `status` 中 `model_key=ready` 表示当前 profile 已经配置 API key

## 设置中的子页面

部分功能通过 `设置` 进入，而不是放在主页图标中：

| 设置页面 | 用途 |
| --- | --- |
| `Network` / 网络 | Wi-Fi、以太网和蓝牙设置入口 |
| `Ethernet` / 以太网 | 显示有线网络状态 |
| `Language` / 语言 | 切换 launcher 显示语言 |
| `Date & time` / 日期和时间 | 配置 NTP 和时区 |
| `Audio` / 音频 | 选择音频输出和默认音量 |
| `Haptics` / 触觉反馈 | 配置可选 DRV2605 震动效果，可分别控制实体键盘按下反馈和有效触摸控件反馈 |
| `Keyboard settings` / 键盘设置 | 控制键盘自动探测、键盘返回、键盘背光和 F1-F11 热键动作 |
| `Expand storage` / 扩展存储 | 将 rootfs 扩展到当前 SD 卡可用容量 |
| `Sensors` / 传感器 | 显示 AHT20 温湿度和相关传感器状态 |
| `Charger` / 充电器 | 显示和配置 BQ25896 充电相关选项 |

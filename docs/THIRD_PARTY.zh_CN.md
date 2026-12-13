# 来源与许可证

保留各文件头、作者及许可证。根 `LICENSE` 是既有项目的MIT许可（版权声明为FoloToy），不改变第三方文件的权利归属，也不表示本玩法得到官方背书。

| 内容 | 来源/版本 | 许可及说明 |
| --- | --- | --- |
| 桌面和板级基线 | [Waveshare ESP32-S3-Touch-LCD-1.54](https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54)，提交 `5157db7c888e476fd57f8a95020800377447478f`，触屏示例中的Brookesia工程 | 保留上游文件头；本地BSP的 `LICENSE` 为Apache-2.0 |
| `brookesia_core` | [Espressif ESP-Brookesia](https://github.com/espressif/esp-brookesia)，本地manifest为0.6.0-beta2 | `components/brookesia_core/license.txt`，Apache-2.0；有本地集成修改 |
| `esp_xiaozhi` | [esp-iot-solution/esp_xiaozhi](https://github.com/espressif/esp-iot-solution/tree/master/components/esp_xiaozhi)，manifest为0.1.2 | 本地 `license.txt`，Apache-2.0；含连接、音频及工具适配修改，不能直接替换为上游版本 |
| `mcp-c-sdk` | [Espressif组件库](https://components.espressif.com/components/espressif/mcp-c-sdk)，确切快照见组件manifest及锁文件 | 本地 `license.txt`，Apache-2.0；修订过可选参数处理 |
| `main/main.cpp`基线 | Espressif桌面示例 | 保留CC0-1.0文件头；同目录样式文件保留Apache-2.0声明 |
| 日麻核心与应用 | 原按键场风盘逻辑迁移，并在本项目中修改点数、局况、语音和触屏交互 | 保留既有根许可与代码，非麻将平台官方实现 |
| 中文字体子集 | Noto Sans SC / Source Han系列，生成C文件随源码附带 | [FONT-OFL.txt](FONT-OFL.txt)，SIL OFL 1.1，不按MIT重新授权 |
| Squareline演示及其图片 | 官方示例包中已有的LVGL界面演示 | 保留代码原样及原有说明；不是作者原创的场风盘界面，不额外声称独占版权 |
| 内置 `riichi_zh.pcm` | 既有立直短语音，16kHz/16-bit单声道 | 按作者要求随本次资料保留；原开发记录未注明声源或合成服务，未补造独立来源或第三方音色授权声明 |

发行固件还链接LVGL、ESP-IDF、音频编解码器及其他托管组件。确切版本以 `dependencies.lock` 为准，源码构建时由组件管理器拉取。完整包的 `licenses/managed/` 收集了本次实际依赖附带的许可/NOTICE，源码包同样携带，不能只保留根MIT文件。

没有附歌曲、用户SD卡内容、设备账号或云端模型权重。小智平台的账号/网络服务不属于本仓库开源许可范围。Atom Lite干簧管无线触发仅讨论过方案，没有并入当前代码或发行功能。

BSP目录中上游README提到1.85C摄像头板，是原示例遗留命名；本工程实际板型以根README、分区和代码为准，不能据此刷到其他设备。

硬件资料：[产品文档](https://docs.waveshare.net/ESP32-S3-Touch-LCD-1.54)、[使用说明](https://docs.waveshare.net/ESP32-S3-Touch-LCD-1.54/Instructions-For-Use)、[资料页](https://docs.waveshare.net/ESP32-S3-Touch-LCD-1.54/Resources-And-Documents)。上游资料采用链接方式引用，未把硬件文档网站打包改称本项目作品。

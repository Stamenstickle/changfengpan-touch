# 源码构建

刷预编译包无需ESP-IDF。本页用于改代码：安装ESP-IDF **5.5.3**及ESP32-S3工具链，在激活的IDF终端执行。保留 `dependencies.lock`，组件管理器需联网下载依赖；本地修订的 `esp_xiaozhi` 和 `mcp-c-sdk` 不要替换回未修订版本。

## 构建和归档

在项目根目录执行，Windows尽量使用短路径：

```text
idf.py -D SDKCONFIG=build/sdkconfig.validation reconfigure build
python tools/package_firmware.py --python python
```

`sdkconfig.defaults`固定ESP32-S3、16MB Flash、Octal PSRAM等。上面使用独立配置，不依赖本机根 `sdkconfig`；不必先 `set-target` 生成另一套配置。包工具需要同次构建的 `build/sdkconfig.validation`、`flasher_args.json`、ELF和MAP。

生成 `build/mahjong-brookesia-full.bin`、应用镜像，以及 `build/firmware/<完整镜像SHA256>/` 匹配归档。

```text
python tools/package_firmware.py --verify build/firmware/<实际SHA256>
```

原Windows辅助脚本 `tools/build.py`、`tools/validate.py` 有开发机路径兜底，换电脑先设置自己的 `IDF_PATH`。跨平台首选上面的官方 `idf.py`；包工具显式 `--python python` 使用当前IDF Python。

## 回归测试

可选 Atom Lite 无线附件是单独的 ESP32 工程，不使用触屏固件：

```text
python tools/build.py --project accessories/atom-lite --isolated reconfigure build
python accessories/atom-lite/tools/package.py
```

附件配对与四路引脚见[无线立直](WIRELESS_RIICHI.zh_CN.md)。两种固件分别归档，不能互刷。

设置 `IDF_PATH`，准备GCC/Clang或TCC：

```text
python tools/test_host.py --cc gcc
```

脚本输出 `.exe` 后缀，Linux也可执行，不影响编译。覆盖点数/局况/事务/撤销、番符表、语音解析、MCP可选参数、实际荣和服务、连续对话调度及音频DSP。不等于并发、云端识别或实机音频验收。

原Windows环境完整门禁为 `python tools/validate.py --cc gcc`，包含主机测试、defaults重建、固件构建、合并及归档校验，不访问USB。其他环境可分别运行上面的主机和官方构建命令。没有在全新电脑上重装环境实测。

## 源码导航

| 路径 | 职责 |
| --- | --- |
| `main/main.cpp` | 桌面、按键、电源保持 |
| `components/mahjong_core/` | 计分、局况、番符、命令、事务 |
| `components/brookesia_app_mahjong/mahjong_app.cpp` | 触屏菜单、布局、预览确认 |
| `components/brookesia_app_mahjong/mahjong_services.cpp` | 存档、网络、待确认指令 |
| `components/brookesia_app_mahjong/xiaozhi_service.cpp` | 小智连接和MCP工具 |
| `components/brookesia_app_mahjong/network_portal.cpp` | 手机配网页面 |
| `components/brookesia_app_mahjong/utility_service.cpp` | SD媒体、立直音频及传感器 |
| `components/esp32_s3_touch_lcd_1_54/` | 适配本板的BSP和音频驱动 |

字体和图标C文件已包含，普通编译无需重生成。修改文字可参考 `tools/generate_assets.py`，需Pillow、fontTools和Noto Sans SC；工具有原开发机缓存约定，应先阅读再运行。字体许可见 `FONT-OFL.txt`。

## 制作交付包

```text
python release/prepare.py --archive build/firmware/<实际SHA256> --version 2026.12.04
```

生成完整刷机包及源码包，不发布、不连接设备；只接受校验通过且应用源码摘要匹配的归档。更改功能后更新说明和验证记录，再完整验证构建。不得以旧固件冒充新功能结果。ELF/MAP保留原归档供定位，不混入玩家ZIP。

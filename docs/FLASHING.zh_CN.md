# 刷机说明

## 准备

仅支持Waveshare **ESP32-S3-Touch-LCD-1.54触屏版**，16MB Flash、8MB Octal PSRAM、240×240屏幕。请先确认具体板型，芯片相同不代表兼容。

用数据USB线连接，关闭串口监视器。Windows在设备管理器查COM口；Linux常见 `/dev/ttyACM0`，macOS常见 `/dev/cu.usbmodem...`，以实际端口为准。Linux需有串口访问权限。无法识别或一直连接失败时，按住BOOT接入USB，再松开BOOT进入下载模式。

解压完整包，安装Python 3.10+，在解压根目录执行：

```text
python -m pip install -r release/requirements-flash.txt
python release/flash.py --check
```

固定使用esptool 4.12.0；`--check`只检查本地文件，不访问USB。macOS/Linux可在虚拟环境里安装，将 `python` 替换为 `python3`。

## 首次安装／替换其他固件

**写入启动程序、分区表、OTA启动选择及应用，并清空镜像范围内NVS中的牌局、网络、客户端绑定配置。** 不执行全片擦除。旧ota_0及assets物理数据不在覆盖范围，也不属于本包提供的可用功能。

Windows双击 `release/install-windows.cmd` 输入端口；或执行：

```text
python release/flash.py --mode install --port COM9
```

macOS/Linux示例，端口换成实际值：

```text
python3 release/flash.py --mode install --port /dev/ttyACM0
```

脚本写入后再次 `verify_flash` 校验，再复位。只有全部成功才算完成；连接失败不能当作成功。不稳定可加 `--baud 115200` 重试。必要时刷完重新上电。

## 保留配置更新

适用于已运行本项目、同分区表且选择factory启动的设备：

```text
python release/flash.py --mode update --port COM9
```

或双击 `release/update-windows.cmd`。脚本先读取并对比分区表和OTA初始数据，通过后只写 `0x20000` 应用，保留NVS及其他分区。不匹配会停止，不提供强行跳过检查。需要替换整个系统时走首次安装，并接受清除配置的范围。

## 官方烧录工具

Windows也可用乐鑫 [Flash Download Tool](https://dl.espressif.com/public/flash_download_tool.zip)：ESP32-S3、USB、实际串口，DIO、80MHz、16MB、460800。首次安装选择 `firmware/full.bin`，地址 **0x0**，不执行全片擦除；完成后复位。不需要再同时选择其他组成镜像。

| 文件 | 地址 | 用途 |
| --- | --- | --- |
| `full.bin` | `0x0` | 合并镜像，首次安装 |
| `mahjong_brookesia.bin` | `0x20000` | 兼容分区应用更新，不能写到0 |
| `bootloader.bin` | `0x0` | 合并镜像组成部分 |
| `partition-table.bin` | `0x8000` | 合并镜像组成部分 |
| `ota_data_initial.bin` | `0xd000` | 合并镜像组成部分，选择factory |

文件均在 `firmware/`。手动应用更新没有兼容性检查，优先用脚本。

## 启动检查

应显示设置、场风盘、小智、电子相册、音乐、重力小球、麦克风频谱、Squareline桌面。打开场风盘检查四家分数和自风、局数/本场/供托及触摸，再按[使用说明](USAGE.zh_CN.md)配置小智。

本包无需复制原设备assets、SD卡文件或账号数据。没有卡也能手动记分及播放内置短语音。语音需自己的网络及小智账号。现有设备已验证应用更新和启动；**未在全新空白板上实测首次安装**，见[发行验证](RELEASE.zh_CN.md)。

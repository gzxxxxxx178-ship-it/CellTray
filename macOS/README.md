# CellTray for Mac 1.2.0

[下载通用版 ZIP](https://github.com/gzxxxxxx178-ship-it/CellTray/raw/refs/heads/main/downloads/CellTray-macOS.zip) · [SHA-256](../downloads/CellTray-macOS.zip.sha256) · [设备编号表](../COMPATIBILITY.md)

适用于 macOS Ventura 13 及以上，Apple 芯片和 Intel 共用一个安装包。解压后把 CellTray.app 放进“应用程序”，双击启动。程序只显示在菜单栏，主面板显示最低已知电量，读不到百分比时不触发提醒。

## 首次启动

本包使用临时签名，未经 Developer ID 签名和 Apple 公证。若系统提示无法验证开发者，请先确认来源并核对 SHA-256。确认信任后，可在尝试打开后的“系统设置 → 隐私与安全性”中选择“仍要打开”。若系统提示恶意软件或文件已损坏，请停止使用。详见 [Apple 官方指南](https://support.apple.com/zh-cn/102445)。

在终端进入 ZIP 所在目录后，可用以下命令核对页面所列校验值。

```sh
shasum -a 256 CellTray-macOS.zip
```

## 操作

- 单击菜单栏电池图标展开面板。⌘R 或 F5 刷新，P 固定，Esc 收起。每分钟和唤醒后自动刷新。
- ⌘逗号打开提醒设置。三类设备默认均为 20%，可设为 1% 到 100%。只有低于阈值才通知，持续低电量期间不重复发送。电量恢复后再次降低会重新提醒。
- 右键图标或点击面板中的省略号，设置登录启动、测试通知或退出。首次发送通知时会请求授权。
- 更新前先退出旧版。卸载时关闭登录启动，退出并删除应用。

## 设备支持范围

| 连接方式 | 读取条件 |
| --- | --- |
| 蓝牙鼠标、键盘、耳机 | macOS 提供已连接设备和电量信息。部分耳机会分列左耳、右耳与充电盒 |
| 标准 HID | 系统公开 BatteryPercent，或设备描述符声明 Battery Strength、Relative State of Charge |
| USB 接收器 | 复用 Windows 版的 538 条 VID/PID 记录及 34 类协议，另实现 Logitech HID++ 和 F2 查询。仅在接口与报告格式匹配时发送指定查询 |

在 Apple 芯片 Mac 上实测达尔优无线键盘（260D:0037）可读取电量。两种架构均通过模拟协议测试，Intel 架构通过 Rosetta 测试。设备记录包含共享接收器和不同版本，不能据此推断所有型号都在 Mac 上实测过。固件、连接方式和系统权限都会影响读数。电压换算的结果会标明“估算”。

设备未响应时，请先唤醒外设再刷新。未提供电量的有线鼠标仍可能出现在列表中。遇到兼容性问题，可在菜单中复制诊断信息，再手动提交到 [反馈页面](https://github.com/gzxxxxxx178-ship-it/CellTray/issues/new/choose)，附上 Mac 芯片、系统版本、品牌型号和连接方式。请勿提交序列号、蓝牙地址或含个人信息的原始报告。

应用在本机处理设备信息，不自动上传数据。诊断文本不含设备名称、序列号、蓝牙地址或实际电量。主动点击帮助链接会打开浏览器。

## 从源码构建

安装含 Swift、Clang 和 macOS SDK 的 Xcode 命令行工具。在项目根目录运行以下命令。

```sh
./macOS/build.command
dist/CellTray.app/Contents/MacOS/CellTray --test
dist/CellTray.app/Contents/MacOS/CellTray --probe
```

构建会在 dist 生成应用、ZIP 和校验文件。测试使用模拟数据，probe 会查询本机外设。下载区保存已发布的构建，本地重新编译不会覆盖下载区。

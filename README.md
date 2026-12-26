# CellTray · 外设电量

在 **macOS 菜单栏**或 **Windows 托盘**查看鼠标、键盘和耳机的电量。可为三类设备分别设置低电量提醒。

| 系统 | 直接下载 | 使用说明 |
| --- | --- | --- |
| macOS 13 及以上 · Apple 芯片和 Intel | [CellTray-macOS.zip](https://github.com/gzxxxxxx178-ship-it/CellTray/raw/refs/heads/main/downloads/CellTray-macOS.zip) | [Mac 安装与兼容性](macOS/README.md) · [SHA-256](downloads/CellTray-macOS.zip.sha256) |
| Windows x64 | [CellTray.exe](https://github.com/gzxxxxxx178-ship-it/CellTray/releases/latest/download/CellTray.exe) | [Windows 版本与校验值](https://github.com/gzxxxxxx178-ship-it/CellTray/releases) |

[设备兼容表](COMPATIBILITY.md) · [反馈问题](https://github.com/gzxxxxxx178-ship-it/CellTray/issues/new/choose)

## 在 Mac 上使用

解压 ZIP，把 **CellTray.app** 拖到“应用程序”并双击打开。点击屏幕顶部菜单栏的电池图标查看外设，右键可设置登录启动或发送测试通知。无需安装编译工具或额外驱动。

Mac 版使用本地临时签名，未经 Apple 公证。首次打开可能被系统拦截。请先确认下载来源和校验值，再参考 [Apple 的说明](https://support.apple.com/zh-cn/102445)。

## Windows 版

<p>
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="preview-dark.png">
    <img src="preview.png" alt="托盘面板示例，显示鼠标、键盘和耳机电量" width="356">
  </picture>
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="reminders-dark.png">
    <img src="reminders.png" alt="提醒设置示例，三类设备可分别设置开关和阈值" width="388">
  </picture>
</p>

*截图使用示例读数。实际设备能提供哪些电量信息，取决于型号、固件和连接方式。*

## Windows 快速开始

1. 将 **CellTray.exe** 放到固定目录，双击运行。程序仅在托盘启动，重复运行不会打开第二个实例。
2. 在任务栏右下角找到电池图标。图标可能收在 **∧** 里。悬停看摘要，单击打开面板。
3. 点面板左下角的 **提醒设置**，分别调整鼠标、键盘和耳机的开关与阈值。需要随登录启动时，右键托盘图标勾选 **开机自启**。

已在 Windows 11 x64 上测试。当前 EXE 未签名。可在下载目录执行以下命令，并与对应发布页的 SHA-256 校验值核对。

```powershell
Get-FileHash .\CellTray.exe -Algorithm SHA256
```

## 面板和快捷键

| 操作 | 用法 |
| --- | --- |
| 刷新电量 | 打开面板时和每分钟自动刷新。点击刷新按钮或按 `F5` 可手动刷新。电脑从睡眠唤醒后会再次读取 |
| 固定或收起 | 点击图钉或按 `P` 切换置顶。按 `Esc` 取消固定并收起面板 |
| 查看更多设备 | 在面板中滚动鼠标滚轮或按上下方向键 |
| 调整提醒 | 点击 **提醒设置** 或在面板中按 `Ctrl` + `,` |
| 查看版本和兼容表 | 右键托盘图标，打开 **帮助与反馈** |
| 命令行启动 | 无参数和 `--background` 都静默启动。`--show` 直接打开面板 |

托盘图标显示已知的最低电量。25% 及以下为橙色，10% 及以下为红色。图标颜色独立于自定义的提醒阈值。

## 低电量提醒

右键菜单中的 **低电量提醒** 是总开关。关闭它可暂停全部提醒，原有分类设置会保留。三类设备默认都开启提醒，阈值默认为 20%。每类可单独开关，阈值可填写 1 到 100 的整数，点 **保存** 生效。关闭某类提醒不影响读数。

例如三台设备当前都是 25%，下面这组设置只会触发鼠标提醒。

| 设备 | 提醒 | 阈值 | 结果 |
| --- | --- | --- | --- |
| 鼠标 | 开启 | 35% | 低于阈值，提醒 |
| 键盘 | 开启 | 25% | 恰好等于阈值，不提醒 |
| 耳机 | 关闭 | 30% | 不提醒，保留阈值 |

同一轮有多台设备低电量时合并通知。持续低电量期间，同一设备不会每分钟重复提醒。电量恢复到阈值或以上后，再次低于阈值会提醒。重启程序或重新启用对应提醒后会重新检查。无法读取百分比时跳过提醒。

## 设备兼容性

Windows 已实测 **罗技 PRO X Wireless**、**达尔优无线键盘** 和 **迈从 G87 V3（2.4G）**。使用迈从 G87 V3 的 2.4G 接收器时，请使用 Windows 版 v1.1.1 或更高版本。

当前源码的[完整兼容表](COMPATIBILITY.md) 列有 539 条 USB 编号记录、35 类专用协议，以及标准 HID、蓝牙、罗技 HID++ 和 F2 的检测方式。编号可能对应共用接收器、底座或同一产品的多个版本。其他设备主要依据公开协议和模拟报告验证，仍需实机反馈。

| 类别 | 覆盖部分型号的品牌或系列 |
| --- | --- |
| 鼠标 | 罗技、雷蛇、雷柏、迈从、达尔优、VGN、ATK、VXE、Pulsar、ROG、赛睿、海盗船等 |
| 键盘 | 达尔优、狼蛛、黑爵、迈从、Akko、MonsGeek、雷蛇、ROG、VGN、RK 等 |
| 耳机 | 赛睿 Arctis、HyperX Cloud、海盗船、雷蛇、索尼 INZONE Buds、迈从、FIFINE、罗技 G735 等 |

## 常见问题

| 现象 | 建议 |
| --- | --- |
| 没有发现设备 | 确认 Windows 已连接设备，唤醒外设后按 `F5`。蓝牙和 USB 接收器可能提供不同的读数 |
| 设备未响应 | 移动鼠标或按键唤醒设备后重试。部分雷柏设备需要等接收器主动推送 |
| 暂不支持电量 | 用面板上的 `VID:PID` 搜索[兼容表](COMPATIBILITY.md)，或提交适配请求 |
| 显示“估算”或没有百分比 | 部分设备只报告电压或档位。电压换算的百分比会标注“估算” |
| 没有收到通知 | 先右键 **发送测试通知**，再检查 Windows 通知和勿扰设置。若测试成功，检查提醒总开关、分类开关和实际电量。测试通知不更改提醒状态 |
| 开机自启已勾选但未启动 | 检查任务管理器中的“启动应用”。移动 EXE 后，退出旧实例，从新位置运行并重新勾选 |

**反馈设备问题**时，右键打开 **帮助与反馈 → 复制设备诊断信息**，检查内容后手动粘贴到[反馈表单](https://github.com/gzxxxxxx178-ship-it/CellTray/issues/new/choose)。诊断摘要包含程序版本、设备类别、连接方式、读取状态和可用的 USB 厂商及产品编号，不包含设备名称、序列号、蓝牙地址或实际电量。请另外填写品牌与型号。

## 更新、卸载与隐私

- **更新**　右键托盘图标选择 **退出**，用新 EXE 覆盖原文件后运行。原路径的自启快捷方式和提醒设置会保留。
- **卸载**　取消勾选 **开机自启**，退出程序，删除 EXE。若要清除提醒偏好，可在退出后删除当前用户的 `HKEY_CURRENT_USER\Software\CellTray` 注册表项。
- **本地运行**　电量查询、提醒和设置均在本机完成，程序不自动联网或上传设备数据。主动打开帮助链接时会调用默认浏览器。自启使用当前用户启动文件夹中的 `CellTray.lnk`，不会随 EXE 复制到其他电脑。

## 开发与反馈

查看[更新记录](CHANGELOG.md)或[提交问题](https://github.com/gzxxxxxx178-ship-it/CellTray/issues/new/choose)。提交新协议时，请提供对应的 USB 编号、报告长度与回复解析测试，并更新[兼容表](COMPATIBILITY.md)。请用模拟数据替代含有真实设备标识的原始记录。

### 构建和检查

使用 64 位 Windows PowerShell 或 PowerShell 7。首次构建会在 build 目录下载并校验 Zig 0.14.1 工具链，仅编译时使用。覆盖 dist 下的程序前，先从托盘退出当前版本。

```powershell
.\build.ps1             # 生成 dist\CellTray.exe
.\build.ps1 -Test       # 运行测试并生成程序
.\build.ps1 -TestOnly   # 只测试，不覆盖正在运行的程序
.\build.ps1 -StageOnly  # 编译到 build 目录，保留运行中的版本
.\build\NativeTests.exe --test-notification  # 构建测试程序后，单独发送一条标为测试的 Windows 通知
```

常规测试使用临时注册表项检查设置保存，用模拟读数验证提醒阈值、合并和去重，不发送通知。测试还会检查全部编号和模拟回包，再查询本机设备，在 build 目录生成界面快照，并短暂显示测试面板。测试直接触发程序内的定时器和托盘事件，检查静默启动、弹窗位置、刷新、固定和收起，输出内存和句柄统计。

## 开源许可

CellTray 使用 [MIT 许可证](LICENSE)。部分协议和设备数据来自 Battery Hub，保留其 [MIT 许可声明](src/LICENSE-BatteryHub.txt)。两份声明均嵌入 EXE。详细来源见[兼容表中的参考和许可](COMPATIBILITY.md#参考和许可)。

## 接口参考

- [Microsoft GATT 特征值查询](https://learn.microsoft.com/en-us/windows/win32/api/bluetoothleapis/nf-bluetoothleapis-bluetoothgattgetcharacteristicvalue) 和 [Windows 蓝牙连接状态与电量属性](https://github.com/beatcracker/WmiPnp)
- [Logitech HID++ 2.0](https://github.com/Logitech/cpg-docs/blob/master/hidpp20/README.rst) 和 [Linux HID++ 电量字段定义](https://github.com/torvalds/linux/blob/master/drivers/hid/hid-logitech-hidpp.c)
- [达尔优 TG/HS 接收器兼容记录](https://github.com/wushuai0802/myfinder-device-battery/blob/main/docs/compatibility.md)

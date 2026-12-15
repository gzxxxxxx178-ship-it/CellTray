# 外设电量 · CellTray

CellTray 是一款轻量的 Windows 托盘工具，可以查看无线鼠标、键盘和耳机的电量，按设备类型设置低电量提醒。原生 C++ 编写，单文件免安装，运行时无需额外安装框架或驱动。

**[下载 CellTray.exe（Windows x64）](https://github.com/gzxxxxxx178-ship-it/CellTray/releases/latest/download/CellTray.exe)** · [版本与校验值](https://github.com/gzxxxxxx178-ship-it/CellTray/releases) · [设备兼容表](COMPATIBILITY.md)

将 EXE 保存到固定目录，双击运行，再点击任务栏右下角的电池图标。程序启动时不弹出面板。已在 Windows 11 x64 上构建并测试。

<p>
  <img src="preview.png" alt="鼠标和键盘电量面板" width="356">
  <img src="reminders.png" alt="按设备类型设置低电量提醒" width="326">
</p>

## 使用

- 左键单击任务栏右下角的电池图标，打开或收起面板。找不到图标时点开 **∧**，可以把图标拖到常驻区域。
- 悬停查看电量摘要。图标按已知的最低电量显示，25% 及以下为橙色，10% 及以下为红色。
- 打开面板时立即查询，此后每分钟自动刷新。也可以单击刷新按钮或按 F5。
- 图钉让面板保持在最上层。未固定时，点击外部即可收起。按 Esc 收起并取消固定。
- 右键菜单可以刷新、打开系统蓝牙设置、切换开机自启或退出。重复启动时保持单实例，不弹窗。
- 无参数和 `--background` 都静默启动。要直接查看面板，可用 `--show`。

## 低电量提醒

右键点击托盘图标，选择 **提醒设置**。每行右侧的开关控制一类设备的通知，中间的输入框设置提醒阈值，范围为 1% 到 100%。点 **保存** 生效，点 **取消** 或按 Esc 放弃修改。关闭某类通知后，输入框会变灰，重新开启时会保留原来的阈值。电量显示和刷新不受影响。

右键菜单中的 **低电量提醒** 是总开关，关闭后暂停全部通知，重新开启时保留各类设备的选择。三类提醒默认都开启，阈值默认为 20%。升级时沿用之前的阈值和总开关状态。

例如鼠标设为 35%、键盘设为 15%、耳机设为 30%，当三台设备电量都是 25% 时，只有鼠标和耳机会提醒。键盘电量等于 15% 时不会提醒，低于 15% 时才会提醒。

程序在刷新时检查电量。同一轮有多台设备低电量时合并通知。每台设备在本次运行中只提醒一次，读到电量恢复到阈值或以上后，下次低于阈值会再次提醒。休眠或没有读数时跳过检查。重启程序或重新开启提醒后会重新检查。Windows 通知设置和勿扰模式可能影响横幅显示。

开关和阈值保存在当前用户的 `HKEY_CURRENT_USER\Software\CellTray` 下，不随 EXE 复制到其他电脑。

## 登录时启动

右键点击托盘图标，勾选 **开机自启** 即可在当前用户登录后静默运行。再次点击即可取消，不影响本次运行。新电脑上默认关闭。该选项仅管理当前用户启动文件夹中的 `CellTray.lnk`，指向当前 EXE 并附带 `--background`。移动或重命名程序后，在新位置运行并重新勾选即可。

菜单勾选表示快捷方式已指向当前程序。如果曾在任务管理器的“启动应用”中手动禁用 CellTray，还需在那里重新启用。

## 设备范围

[完整兼容表与硬件 ID](COMPATIBILITY.md) 可用 Ctrl+F 搜索。应用内置 538 条 USB 编号记录及 34 类专用协议，另有标准 HID、蓝牙、罗技 HID++ 和 F2 路径。不同版本可能共用编号或有不同的报告布局。

| 路径 | 范围 |
| --- | --- |
| 鼠标 | 罗技、雷蛇、雷柏、迈从、达尔优、VGN、ATK、VXE、Pulsar、ROG、赛睿、海盗船等部分设备 |
| 键盘 | 达尔优、狼蛛、黑爵、迈从、Akko、MonsGeek、雷蛇、ROG、VGN、RK 等部分设备 |
| 耳机 | 赛睿 Arctis、HyperX Cloud、海盗船、雷蛇、索尼 INZONE Buds、迈从、FIFINE、罗技 G735 等部分设备 |
| 蓝牙及标准 HID | 按实际暴露的电量属性或报告读取，品牌不限 |

本机实测为 PRO X Wireless 及达尔优无线键盘。其他设备使用公开协议信息与模拟报告验证逻辑，不能保证每个固件都能读取。接收器新插入时会自动刷新。休眠的设备可在唤醒后按 F5。雷柏部分设备仅被动监听，在接收器没有推送时可能显示未响应。对未适配的 USB 接收器，可根据面板上的硬件编号查表。没有电量数据时不显示虚构百分比。

应用不联网、不上传读数、不修改外设配置，不依赖常驻服务或外部设备数据库。复制单个 EXE 到其他 Windows x64 电脑即可运行。开机启动快捷方式只保留在原电脑。

## 构建和检查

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

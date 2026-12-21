import ServiceManagement
import SwiftUI
import UserNotifications

final class Tray: NSObject, NSApplicationDelegate, ObservableObject, NSPopoverDelegate,
  UNUserNotificationCenterDelegate
{
  @Published var devices = [Device]()
  @Published var pinned = false
  @Published var busy = false
  @Published var updated = ""
  @Published var message = ""
  @Published var editing = false
  var settings = Settings.load()
  var alerts = Alerts()
  var sending = false
  let popup = NSPopover()
  lazy var item = NSStatusBar.system.statusItem(withLength: NSStatusItem.variableLength)
  let notifications = UNUserNotificationCenter.current()

  func applicationDidFinishLaunching(_ notification: Notification) {
    notifications.delegate = self
    popup.behavior = .transient
    popup.delegate = self
    popup.contentViewController = NSHostingController(rootView: Panel(app: self))
    let button = item.button!
    button.imagePosition = .imageLeading
    button.target = self
    button.action = #selector(click)
    button.sendAction(on: [.leftMouseUp, .rightMouseUp])
    render()
    NSEvent.addLocalMonitorForEvents(matching: .keyDown) { [weak self] e in
      guard let self, self.popup.isShown else { return e }
      switch (e.keyCode, e.modifierFlags.contains(.command)) {
      case (53, _): self.close()
      case (96, _), (15, true): self.refresh()
      case (35, false): self.pin()
      case (43, true): self.editing = true
      case (12, true): NSApp.terminate(nil)
      default: return e
      }
      return nil
    }
    Timer.scheduledTimer(withTimeInterval: 60, repeats: true) { [weak self] _ in self?.refresh() }
    NSWorkspace.shared.notificationCenter.addObserver(
      self, selector: #selector(wake), name: NSWorkspace.didWakeNotification, object: nil)
    if CommandLine.arguments.contains("--show") { show() } else { refresh() }
  }
  @objc func wake() { DispatchQueue.main.asyncAfter(deadline: .now() + 2) { self.refresh() } }
  func applicationShouldHandleReopen(_ sender: NSApplication, hasVisibleWindows flag: Bool) -> Bool
  {
    show()
    return true
  }
  func show() {
    NSApp.activate(ignoringOtherApps: true)
    if !popup.isShown {
      popup.show(relativeTo: item.button!.bounds, of: item.button!, preferredEdge: .minY)
    }
    popup.contentViewController?.view.window?.makeKey()
    refresh()
  }
  func pin() {
    pinned.toggle()
    popup.behavior = pinned ? .applicationDefined : .transient
    popup.contentViewController?.view.window?.level = pinned ? .floating : .popUpMenu
  }
  func close() { popup.performClose(nil) }
  func popoverDidClose(_ notification: Notification) {
    pinned = false
    editing = false
    popup.behavior = .transient
  }
  @objc func click() {
    if NSApp.currentEvent?.type == .rightMouseUp
      || NSApp.currentEvent?.modifierFlags.contains(.control) == true
    {
      menu()
    } else if popup.isShown {
      close()
    } else {
      show()
    }
  }
  func render() {
    let n = devices.compactMap(\.level).min()
    let button = item.button!
    let step = n.map { min(100, ($0 + 12) / 25 * 25) } ?? 0
    button.image = NSImage(systemSymbolName: "battery.\(step)", accessibilityDescription: "外设电量")
    button.title = n.map { " \($0)%" } ?? ""
    button.contentTintColor = (n ?? 100) <= 10 ? .systemRed : (n ?? 100) <= 25 ? .systemOrange : nil
    button.toolTip =
      devices.isEmpty
      ? "CellTray · 外设电量"
      : devices.map { d in d.name + "  " + (d.level.map { "\($0)%" } ?? d.note) }.joined(
        separator: "\n")
  }
  func refresh() {
    guard !busy else { return }
    busy = true
    DispatchQueue.global(qos: .utility).async {
      let list = scan()
      DispatchQueue.main.async {
        self.devices = list
        self.updated = "更新于 " + Date().formatted(date: .omitted, time: .standard)
        self.busy = false
        self.render()
        self.check()
      }
    }
  }
  func apply(_ new: Settings) {
    settings = new
    settings.save()
    check()
  }
  func check() {
    let low = alerts.pending(devices, settings)
    guard !low.isEmpty, !sending else { return }
    sending = true
    notify("外设电量低", low.map { "\($0.name)  \($0.level!)%" }.joined(separator: "\n")) { success in
      self.sending = false
      if success {
        self.alerts.delivered(low)
        _ = self.alerts.pending(self.devices, self.settings)
      }
    }
  }
  func notify(_ title: String, _ body: String, done: @escaping (Bool) -> Void) {
    func finish(_ error: String) {
      DispatchQueue.main.async {
        self.message = error
        done(error.isEmpty)
      }
    }
    notifications.requestAuthorization(options: [.alert, .sound]) { ok, error in
      guard ok else {
        finish(error?.localizedDescription ?? "请在系统设置 → 通知中允许 CellTray 发送通知")
        return
      }
      let content = UNMutableNotificationContent()
      content.title = title
      content.body = body
      content.sound = .default
      self.notifications.add(
        UNNotificationRequest(identifier: UUID().uuidString, content: content, trigger: nil)
      ) { finish($0?.localizedDescription ?? "") }
    }
  }
  func userNotificationCenter(
    _ center: UNUserNotificationCenter, willPresent notification: UNNotification,
    withCompletionHandler completionHandler: @escaping (UNNotificationPresentationOptions) -> Void
  ) { completionHandler([.banner, .sound]) }
  func menu() {
    let m = NSMenu()
    func add(_ title: String, _ action: Selector, _ on: Bool = false) {
      let entry = m.addItem(withTitle: title, action: action, keyEquivalent: "")
      entry.target = self
      entry.state = on ? .on : .off
    }
    add("低电量提醒", #selector(toggle), settings.enabled)
    add("发送测试通知", #selector(testNotification))
    add("登录时启动", #selector(login), SMAppService.mainApp.status == .enabled)
    m.addItem(.separator())
    add("复制设备诊断信息", #selector(copyInfo))
    add("帮助与反馈", #selector(help))
    m.addItem(.separator())
    add("退出 CellTray", #selector(quit))
    m.popUp(positioning: nil, at: NSPoint(x: 0, y: -2), in: item.button)
  }
  @objc func toggle() {
    var s = settings
    s.enabled.toggle()
    apply(s)
  }
  @objc func testNotification() {
    notify("CellTray", "这是外设电量的测试通知。") { ok in if !ok { self.show() } }
  }
  @objc func login() {
    let service = SMAppService.mainApp
    do {
      if service.status == .enabled {
        try service.unregister()
      } else if service.status == .requiresApproval {
        SMAppService.openSystemSettingsLoginItems()
      } else {
        try service.register()
        if service.status == .requiresApproval { SMAppService.openSystemSettingsLoginItems() }
      }
    } catch {
      message = "登录项设置失败，请尝试移到应用程序目录后重试。" + error.localizedDescription
      show()
    }
  }
  @objc func copyInfo() {
    NSPasteboard.general.clearContents()
    NSPasteboard.general.setString(
      (["CellTray macOS 1.2.0"] + devices.map(\.diagnostic)).joined(separator: "\n"),
      forType: .string)
  }
  @objc func help() {
    NSWorkspace.shared.open(
      URL(string: "https://github.com/gzxxxxxx178-ship-it/CellTray/issues/new/choose")!)
  }
  @objc func quit() { NSApp.terminate(nil) }
}

if CommandLine.arguments.contains("--test") {
  tests()
  exit(0)
}
if CommandLine.arguments.contains("--probe") {
  for d in scan() { print(d.diagnostic, d.level as Any) }
  exit(0)
}
let application = NSApplication.shared
let delegate = Tray()
application.delegate = delegate
application.run()

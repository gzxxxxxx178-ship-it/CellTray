import SwiftUI

struct Panel: View {
  @ObservedObject var app: Tray
  @State private var draft = Settings()
  var body: some View {
    VStack(spacing: 14) {
      HStack {
        Text(app.editing ? "提醒设置" : "外设电量").font(.title2.bold())
        Spacer()
        if !app.editing {
          Button {
            app.pin()
          } label: {
            Image(systemName: app.pinned ? "pin.fill" : "pin")
          }.help("固定面板 (P)")
          Button {
            app.refresh()
          } label: {
            Image(systemName: "arrow.clockwise")
          }.help("刷新 (⌘R 或 F5)").disabled(app.busy)
          Button {
            app.menu()
          } label: {
            Image(systemName: "ellipsis.circle")
          }.help("更多选项")
        }
      }.buttonStyle(.borderless)
      if app.editing {
        Toggle("低电量提醒", isOn: $draft.enabled).toggleStyle(.switch).onAppear { draft = app.settings }
        Divider()
        ForEach(Kind.allCases, id: \.self) { k in
          HStack {
            Toggle(
              k.rawValue,
              isOn: Binding(get: { draft.rules[k]!.enabled }, set: { draft.rules[k]?.enabled = $0 })
            )
            Spacer()
            Text("\(draft.rules[k]?.threshold ?? 20)%").monospacedDigit()
            Stepper(
              "",
              value: Binding(
                get: { draft.rules[k]!.threshold }, set: { draft.rules[k]?.threshold = $0 }),
              in: 1...100
            ).labelsHidden()
          }
          Slider(
            value: Binding(
              get: { Double(draft.rules[k]?.threshold ?? 20) },
              set: { draft.rules[k]?.threshold = Int($0) }), in: 1...100, step: 1)
        }
        Text("低于设定值时提醒一次，电量恢复后重新计数。").font(.caption).foregroundStyle(.secondary)
        HStack {
          Spacer()
          Button("取消") { app.editing = false }
          Button("保存") {
            app.apply(draft)
            app.editing = false
          }.buttonStyle(.borderedProminent)
        }
      } else {
        if app.devices.isEmpty {
          VStack(spacing: 10) {
            Image(systemName: "battery.0").font(.largeTitle)
            Text(app.busy ? "正在读取外设…" : "未发现设备，请连接或唤醒外设")
          }.foregroundStyle(.secondary).frame(maxWidth: .infinity, minHeight: 112)
        } else {
          ScrollView {
            VStack(spacing: 8) {
              ForEach(app.devices) { d in
                HStack(spacing: 12) {
                  Image(systemName: d.kind.icon).font(.title2).foregroundStyle(.secondary).frame(
                    width: 30)
                  VStack(alignment: .leading, spacing: 6) {
                    HStack {
                      Text(d.name).fontWeight(.semibold).lineLimit(1).help(d.name)
                      Spacer()
                      if let n = d.level {
                        Text("\(n)%").font(.headline.monospacedDigit()).foregroundColor(tint(n))
                      }
                    }
                    Text(
                      [d.link, d.usb, d.note].filter { !$0.isEmpty }.joined(
                        separator: " · ")
                    ).font(.caption).foregroundStyle(.secondary)
                    if let n = d.level { ProgressView(value: Double(n), total: 100).tint(tint(n)) }
                  }
                }.padding(12).frame(height: 78).background(
                  .primary.opacity(0.055), in: RoundedRectangle(cornerRadius: 12))
              }
            }
          }.frame(height: CGFloat(min(app.devices.count, 4) * 86 - 8))
        }
        if app.devices.contains(where: { $0.note == "系统拒绝访问 HID" }) {
          Button("检查系统设置中的「输入监控」权限") {
            NSWorkspace.shared.open(
              URL(
                string:
                  "x-apple.systempreferences:com.apple.preference.security?Privacy_ListenEvent")!)
          }.buttonStyle(.link)
        }
        Divider()
        HStack {
          Button {
            app.editing = true
          } label: {
            Label("提醒设置", systemImage: "bell")
          }.buttonStyle(.borderless)
          Spacer()
          Text(app.busy ? "刷新中…" : app.updated).font(.caption).foregroundStyle(.secondary)
        }
      }
      if !app.message.isEmpty {
        Text(app.message).font(.caption).foregroundStyle(.secondary).fixedSize(
          horizontal: false, vertical: true)
      }
    }.padding(18).frame(width: 360).fixedSize(horizontal: false, vertical: true)
  }
  func tint(_ n: Int) -> Color { n <= 10 ? .red : n <= 25 ? .orange : .green }
}

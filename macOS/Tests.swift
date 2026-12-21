import Foundation

func tests() {
  precondition(ctTests() == 0)
  let sample =
    #"{"SPBluetoothDataType":[{"device_connected":[{"AirPods":{"device_batteryLevelLeft":"45%","device_batteryLevelRight":"0%","device_batteryLevelCase":"100%"}},{"Keyboard":{"device_batteryLevel":"101%"}}]}]}"#
  let items = bluetooth(Data(sample.utf8), merging: [])
  precondition(items.map(\.level) == [45, 0, 100, nil])
  precondition(!items[0].diagnostic.contains("45") && !items[0].diagnostic.contains("AirPods"))
  var alerts = Alerts()
  var prefs = Settings()
  func key(_ value: Int?) -> Device {
    Device(id: "k", name: "Test", kind: .keyboard, link: "USB", level: value)
  }
  precondition(alerts.pending([key(20), key(nil)], prefs).isEmpty)
  let low = [key(19), items[1]]
  precondition(alerts.pending(low, prefs).count == 2)
  alerts.delivered(low)
  precondition(alerts.pending([key(nil)], prefs).isEmpty)
  precondition(alerts.pending(low, prefs).isEmpty)
  _ = alerts.pending([key(20)], prefs)
  precondition(alerts.pending(low, prefs).count == 1)
  alerts.delivered(low)
  prefs.rules[.audio]?.enabled = false
  precondition(alerts.pending(low, prefs).isEmpty)
  prefs.rules[.audio]?.enabled = true
  precondition(alerts.pending(low, prefs).map(\.kind) == [.audio])
  prefs.enabled = false
  precondition(alerts.pending(low, prefs).isEmpty)
  prefs.enabled = true
  precondition(alerts.pending(low, prefs).count == 2)
  print("键盘协议、蓝牙解析、诊断脱敏和低电量提醒测试通过")
}

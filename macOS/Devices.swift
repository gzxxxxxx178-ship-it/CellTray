import Foundation
import IOKit.hid

enum Kind: String, CaseIterable, Codable {
  case mouse = "鼠标"
  case keyboard = "键盘"
  case audio = "耳机"
  var icon: String {
    switch self {
    case .mouse: return "computermouse"
    case .keyboard: return "keyboard"
    case .audio: return "headphones"
    }
  }
}

struct Device: Identifiable {
  let id: String
  let name: String
  let kind: Kind
  let link: String
  let level: Int?
  var note = ""
  var usb = ""
  var diagnostic: String {
    [kind.rawValue, link, usb, level == nil ? note : "读取成功"].filter { !$0.isEmpty }.joined(
      separator: " · ")
  }
}

func property(_ service: io_service_t, _ key: String, ancestors: Bool = false) -> Any? {
  if ancestors {
    return IORegistryEntrySearchCFProperty(
      service, kIOServicePlane, key as CFString, nil,
      IOOptionBits(kIORegistryIterateRecursively | kIORegistryIterateParents))
  }
  return IORegistryEntryCreateCFProperty(service, key as CFString, nil, 0)?.takeRetainedValue()
}

func hidDevices() -> [Device] {
  var iterator: io_iterator_t = 0
  guard
    IOServiceGetMatchingServices(kIOMainPortDefault, IOServiceMatching("IOHIDDevice"), &iterator)
      == 0
  else { return [] }
  defer { IOObjectRelease(iterator) }
  var groups = [String: [Device]]()
  var resolved = Set<String>()
  while case let s = IOIteratorNext(iterator), s != 0 {
    defer { IOObjectRelease(s) }
    func number(_ key: String) -> Int32 { property(s, key) as? Int32 ?? -1 }
    let transport = property(s, "Transport") as? String ?? ""
    let usb = transport == "USB"
    guard usb || transport.hasPrefix("Bluetooth") else { continue }
    let vid = number("VendorID")
    let pid = number("ProductID")
    let page = number("PrimaryUsagePage")
    let usage = number("PrimaryUsage")
    let name = (property(s, "Product") as? String ?? "").trimmingCharacters(in: .whitespaces)
    let location = (property(s, "LocationID") as? NSNumber)?.stringValue ?? name
    let identity = usb ? location : (property(s, "SerialNumber") as? String ?? name)
    let key = "\(transport)-\(vid)-\(pid)-\(identity)"
    if resolved.contains(key) { continue }
    let code = usb && vid >= 0 && pid >= 0 ? String(format: "%04X:%04X", vid, pid) : ""
    var profile = CTReading()
    let known = usb && ctProfile(vid, pid, &profile)
    func title(_ row: CTReading) -> String {
      withUnsafeBytes(of: row.name) { String(decoding: $0.prefix { $0 != 0 }, as: UTF8.self) }
    }
    func kind(_ value: Int32) -> Kind {
      switch value {
      case 0: return .mouse
      case 1: return .keyboard
      case 2: return .audio
      default:
        if page == 1 && usage == 6 || name.lowercased().contains("keyboard") { return .keyboard }
        if page == 1 && [2, 5].contains(usage) || name.lowercased().contains("mouse") {
          return .mouse
        }
        return .audio
      }
    }
    let category = kind(known ? profile.kind : 3)
    let fallback = known ? title(profile) : name.isEmpty ? category.rawValue : name
    let link = usb ? (known && !profile.cable ? "2.4 GHz" : "USB") : "蓝牙"
    let level = Int(number("BatteryPercent"))
    if (0...100).contains(level) {
      groups[key] = [
        Device(id: key, name: fallback, kind: category, link: link, level: level, usb: code)
      ]
      resolved.insert(key)
      continue
    }
    let iface = property(s, "bInterfaceNumber", ancestors: true) as? Int32 ?? -1
    var rows = [CTReading](repeating: CTReading(), count: 6)
    let count = ctRead(s, usb ? vid : -1, usb ? pid : -1, page, usage, iface, &rows)
    if count > 0 {
      groups[key] = rows.prefix(Int(count)).map { row in
        let label = title(row)
        let flags = [row.estimated ? "估算" : "", row.charging ? "充电中" : ""].filter { !$0.isEmpty }
        return Device(
          id: key + "-\(row.slot)-" + label, name: label.isEmpty ? fallback : label,
          kind: row.kind == 3 ? category : kind(row.kind), link: link, level: Int(row.level),
          note: flags.joined(separator: " · "), usb: code)
      }
      resolved.insert(key)
    } else if count < 0
      || (groups[key] == nil
        && (known || (page == 1 && [2, 6].contains(usage)) || name.lowercased().contains("headset")))
    {
      let note = count == -2 ? "系统拒绝访问 HID" : count == -1 ? "未响应，请唤醒设备" : known ? "接口不匹配" : "未提供电量"
      groups[key] = [
        Device(
          id: key, name: fallback, kind: category, link: link, level: nil, note: note, usb: code)
      ]
    }
  }
  return groups.values.flatMap { $0 }
}

func bluetooth(_ data: Data, merging hid: [Device]) -> [Device] {
  guard let root = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
    let groups = root["SPBluetoothDataType"] as? [[String: Any]]
  else { return hid }
  var result = hid
  for group in groups {
    let rows = group["device_connected"] as? [[String: [String: Any]]] ?? []
    for row in rows {
      for (name, fields) in row {
        let text =
          (name + " " + (fields["device_minorType"] as? String ?? "") + " "
          + (fields["device_majorType"] as? String ?? "")).lowercased()
        func matches(_ words: [String]) -> Bool { words.contains { text.contains($0) } }
        let kind: Kind
        if matches(["keyboard", "键盘", "キーボード"]) {
          kind = .keyboard
        } else if matches(["mouse", "trackpad", "鼠标", "触控板", "マウス"]) {
          kind = .mouse
        } else if matches([
          "audio", "head", "earbud", "耳麦", "buds", "イヤホン", "ヘッド", "airpods", "beats", "耳机", "音频",
        ]) {
          kind = .audio
        } else {
          continue
        }
        let id = fields["device_address"] as? String ?? name
        var found = [Device]()
        for (suffix, label) in [("Left", "左耳"), ("Right", "右耳"), ("Case", "充电盒"), ("", "")] {
          guard let raw = fields["device_batteryLevel" + suffix],
            let value = Int(
              String(describing: raw).trimmingCharacters(in: CharacterSet(charactersIn: " %"))),
            (0...100).contains(value)
          else { continue }
          if suffix.isEmpty && found.contains(where: { !$0.id.hasSuffix("-Case") }) { continue }
          found.append(
            Device(
              id: "bt-\(id)-\(suffix)", name: label.isEmpty ? name : name + " · " + label,
              kind: kind, link: "蓝牙", level: value))
        }
        if let i = result.firstIndex(where: { $0.link == "蓝牙" && $0.name == name }) {
          if found.isEmpty || result[i].level != nil { continue }
          result.remove(at: i)
        }
        if found.isEmpty {
          found.append(
            Device(id: "bt-" + id, name: name, kind: kind, link: "蓝牙", level: nil, note: "未提供电量"))
        }
        result += found
      }
    }
  }
  return result
}

func scan() -> [Device] {
  let hid = hidDevices()
  let task = Process()
  let pipe = Pipe()
  task.executableURL = URL(fileURLWithPath: "/usr/sbin/system_profiler")
  task.arguments = ["-json", "-timeout", "6", "SPBluetoothDataType"]
  task.standardOutput = pipe
  task.standardError = FileHandle.nullDevice
  guard (try? task.run()) != nil else { return hid }
  let data = pipe.fileHandleForReading.readDataToEndOfFile()
  task.waitUntilExit()
  return bluetooth(data, merging: hid).sorted {
    ($0.level ?? 101, $0.name) < ($1.level ?? 101, $1.name)
  }
}

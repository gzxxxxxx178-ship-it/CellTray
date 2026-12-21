import Foundation

struct Rule: Codable {
  var enabled = true
  var threshold = 20
}
struct Settings: Codable {
  var enabled = true
  var rules = Dictionary(uniqueKeysWithValues: Kind.allCases.map { ($0, Rule()) })
  static func load() -> Self {
    guard let data = UserDefaults.standard.data(forKey: "settings"),
      let value = try? JSONDecoder().decode(Self.self, from: data),
      Kind.allCases.allSatisfy({ (1...100).contains(value.rules[$0]?.threshold ?? 0) })
    else { return Self() }
    return value
  }
  func save() { UserDefaults.standard.set(try? JSONEncoder().encode(self), forKey: "settings") }
}
struct Alerts {
  var warned = [String: Kind]()
  mutating func pending(_ devices: [Device], _ settings: Settings) -> [Device] {
    warned = warned.filter { settings.enabled && settings.rules[$0.value]?.enabled == true }
    return devices.filter { d in
      guard let level = d.level, let rule = settings.rules[d.kind], settings.enabled, rule.enabled
      else { return false }
      if level >= rule.threshold {
        warned.removeValue(forKey: d.id)
        return false
      }
      return warned[d.id] == nil
    }
  }
  mutating func delivered(_ devices: [Device]) {
    for d in devices { warned[d.id] = d.kind }
  }
}

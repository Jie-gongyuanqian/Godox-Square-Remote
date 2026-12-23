import AppKit
import SwiftUI

private let messages = [
  "LOCKED": "请在方屏解锁", "USB_LOCKED": "请在方屏允许 USB 控制", "SCANNING": "方屏正在扫频",
  "SOLO_ACTIVE": "请先退出 SOLO", "HSS_PROFILE": "请先关闭 HSS", "HSS_LIMIT": "高速同步下限为 1/16",
  "COOLDOWN": "试闪需间隔 4 秒", "PROFILE_CONFLICT": "当前功率或预设超出模板",
  "LIMIT": "已到功率边界", "OFF": "请先开启灯组", "LAST_GROUP": "至少保留一组", "REPLAY": "等待串口序号同步",
]

final class Controls: ObservableObject {
  let hub: Hub
  @Published var state: Snapshot?
  @Published var hovered: Int?
  @Published var selected = 0
  @Published var linked = false
  @Published var waiting = false
  @Published var status = "寻找方屏…"
  @Published var notice = ""
  @Published var shortcuts = false
  @Published var presets = false
  @Published var address = false
  @Published var ch = 1
  @Published var id = 0
  var cardRects = [Int: CGRect]()
  var hide: (() -> Void)?
  var hotkeys: ((Bool) -> Void)?
  private var messageID = 0
  private var scrollGroup = -1
  private var sum: Double = 0
  private var lastWheel = 0.0
  private var lastTick = 0.0
  private var lastTest = -10.0
  init(_ hub: Hub) {
    self.hub = hub
    hub.update = { [weak self] value, err in self?.receive(value, err) }
  }
  var usable: Bool { state?.locked == 0 && !waiting }
  func receive(_ value: Snapshot?, _ msg: String) {
    if let s = value {
      if let old = state, old.cfg.ch != s.cfg.ch || old.cfg.id != s.cfg.id {
        linked = false
        address = false
      }
      if s.solo != 0 {
        selected = s.solo.trailingZeroBitCount
        linked = false
      }
      if !s.cfg.has(selected) { selected = s.cfg.active.trailingZeroBitCount }
      status = s.locked == 0 ? "USB 已连接" : "方屏已锁定"
    } else {
      linked = false
      presets = false
      address = false
      status = messages[msg] ?? msg
    }
    state = value
  }
  func say(_ msg: String) {
    messageID += 1
    let id = messageID
    notice = msg
    DispatchQueue.main.asyncAfter(deadline: .now() + 2.6) { [weak self] in
      if self?.messageID == id { self?.notice = "" }
    }
  }
  func send(_ command: String, change: [Int]? = nil) {
    guard usable, let s = state else { return }
    let request = Request(cmd: command, ch: s.cfg.ch, id: s.cfg.id)
    waiting = true
    hub.io.async {
      let result = Result { try self.hub.execute(request, expected: s, change: change) }
      DispatchQueue.main.async {
        self.waiting = false
        switch result {
        case .success(let p):
          if !p.err.isEmpty {
            self.say(messages[p.err] ?? p.err)
            return
          }
          if change != nil {
            self.address = false
            self.say("地址已保存 · 请核对灯端并同步")
          }
          if command.hasPrefix("config save") {
            self.say("已保存至 P" + command.suffix(1))
            self.presets = false
          }
          if command.hasPrefix("set preset") {
            self.linked = false
            self.presets = false
            self.say("已发送预设 P" + command.suffix(1))
          }
          if command == "sync" { self.say("已重发 · 请核对灯屏") }
          if command.hasPrefix("test ") { self.say("已发送试闪 · " + command.suffix(1) + " 组") }
        case .failure(let e): self.say(String(describing: e))
        }
      }
    }
  }
  var hint: String {
    if address { return "更改地址不会自动发射" }
    if presets { return "预设保留当前频道和 ID" }
    if let c = state?.cfg, c.type(selected) == "X" && c.step_ev == 0.1 {
      return names[selected] + " 组按 1/3 EV 调节"
    }
    return "方屏设定值 · 滚轮调功"
  }
  func choose(_ g: Int) {
    guard let s = state, s.allowed(g) else { return }
    selected = g
  }
  func adjust(_ g: Int, _ up: Bool) {
    guard usable, let s = state, s.allowed(g), s.on(g), !address && !presets else { return }
    choose(g)
    send((linked ? "set link " : "set \(names[g]) - ") + (up ? "+" : "-"))
  }
  func flash() {
    guard usable, let s = state, s.on(selected), !address && !presets, uptime() - lastTest >= 4
    else { return }
    lastTest = uptime()
    send("test " + names[selected])
  }
  func key(_ k: Int) {
    if k == -1 {
      hotkeys?(false)
      say("快捷键已被占用")
      return
    }
    guard shortcuts, usable, !address, !presets, let s = state else { return }
    switch k {
    case 0, 1: adjust(selected, k == 0)
    case 2, 3:
      for n in 1...4 {
        let i = (selected + (k == 3 ? n : -n) + 4) % 4
        if s.allowed(i) {
          choose(i)
          break
        }
      }
    case 4: flash()
    default: break
    }
  }
  func wheel(_ event: NSEvent, at pt: CGPoint) {
    guard event.momentumPhase.isEmpty, abs(event.scrollingDeltaY) > abs(event.scrollingDeltaX),
      let g = cardRects.first(where: { $0.value.contains(pt) })?.key
    else { return }
    let t = uptime()
    let d = Double(event.scrollingDeltaY)
    if t - lastWheel > 0.20 || g != scrollGroup || d * sum < 0 || event.phase == .began { sum = 0 }
    lastWheel = t
    scrollGroup = g
    if waiting {
      sum = 0
      return
    }
    sum += d
    if (event.hasPreciseScrollingDeltas && abs(sum) < 24) || t - lastTick < 0.110 { return }
    lastTick = t
    adjust(g, sum > 0)
    sum = 0
  }
}

import Foundation

let names = ["A", "B", "C", "D"]
let roles = ["未标注", "主灯", "辅灯", "轮廓", "背景"]
func power(_ p: Int) -> String {
  "1/\(1 << ((p+9)/10))" + (p % 10 == 0 ? "" : "+0.\(10-p%10)")
}
struct Scene: Decodable, Equatable {
  let v, ch, id, x, basic, active, idle, preset_hss: Int
  let live, roles, preset_active: [Int]
  let presets: [[Int]]
  let step_ev: Double
  let hss_enabled: Bool
  func type(_ g: Int) -> String { x & (1 << g) != 0 ? "X" : basic & (1 << g) != 0 ? "L" : "S" }
  func has(_ g: Int) -> Bool { active & (1 << g) != 0 }
  var address: String {
    String(format: "CH %02d   ID %@", ch, id == 0 ? "OFF" : String(format: "%02d", id))
  }
  var step: String { String(format: "%.1f", step_ev) }
  var valid: Bool {
    v == 24 && (1...32).contains(ch) && (0...99).contains(id) && (1...15).contains(active)
      && roles.count == 4 && roles.allSatisfy { (0...4).contains($0) }
      && presets.count == 4 && preset_active.count == 4
      && ([live] + presets).allSatisfy {
        $0.count == 5 && $0.allSatisfy { (0...100).contains($0) }
      }
  }
}
struct Snapshot: Decodable, Equatable {
  let cfg: Scene
  let solo, locked: Int
  let output: [Int]
  func on(_ i: Int) -> Bool { output[0] & (1 << i) != 0 }
  func allowed(_ i: Int) -> Bool { cfg.has(i) && (solo == 0 || solo == (1 << i)) }
  var valid: Bool {
    cfg.valid && [0, 1, 2, 4, 8].contains(solo) && output.count == 5 && output[0] & ~cfg.active == 0
      && output.allSatisfy { (0...100).contains($0) }
  }
}
struct Fault: Error, CustomStringConvertible {
  let description: String
  init(_ s: String) { description = s }
}
func crc(_ s: String) -> String { String(format: "%08x", checksum(s)) }
struct Transmission: Decodable {
  let idx, ch, id, rc: Int
  let hex: String
}

struct Packet {
  let text: String
  let state: Snapshot?
  let err: String
  init(_ data: String, seq: Int, cmd: String, details: [Transmission] = []) throws {
    guard let tail = data.range(of: ",\"crc\":\"", options: .backwards),
      data[tail.lowerBound...] == ",\"crc\":\"\(crc(String(data[..<tail.lowerBound])+"}"))\"}",
      let json = try JSONSerialization.jsonObject(with: Data(data.utf8)) as? [String: Any],
      json["seq"] as? Int == seq, let msg = json["err"] as? String,
      json["ok"] as? Int == (msg.isEmpty ? 1 : 0)
    else { throw Fault("CRC 或序号异常") }
    text = data
    err = msg
    state = try? JSONDecoder().decode(Snapshot.self, from: Data(data.utf8))
    if !msg.isEmpty { return }
    guard state?.valid == true, let count = json["frames"] as? Int, (0...32).contains(count),
      let tx = json["tx"] as? String, tx.utf8.count == 8 * count,
      tx.utf8.allSatisfy({ (48...57).contains($0) || (65...70).contains($0) })
    else { throw Fault("V24 回执格式异常") }
    let bytes = Array(tx.utf8)
    let words = stride(from: 0, to: bytes.count, by: 8).map {
      String(decoding: bytes[$0..<$0 + 8], as: UTF8.self)
    }
    guard words.allSatisfy({ $0.hasPrefix("A9") || $0 == "D5000009" }),
      words.filter({ $0 == "D5000009" }).count == (cmd.hasPrefix("test ") ? 1 : 0),
      !isQuery(cmd) || count == 0
    else { throw Fault("发射回执异常") }
    guard let cfg = state?.cfg else { throw Fault("缺少方屏状态") }
    let sync = String(format: "%04X", 50024 / (cfg.id + 1))
    var last = -1
    for part in details {
      guard part.rc == 0, part.ch == cfg.ch, part.id == cfg.id, part.idx > last,
        part.idx < words.count
      else { throw Fault("发射明细与回执冲突") }
      let word = words[part.idx]
      guard part.hex == "AAAAAAAA" + sync + sync + (word == "D5000009" ? "D509" : word) else {
        throw Fault("发射内容与回执冲突")
      }
      last = part.idx
    }
  }
  // The firmware checks exact JSON order and 1.0 formatting, so edit the original bytes.
  func address(_ ch: Int, _ id: Int) throws -> String {
    guard let s = state, (1...32).contains(ch), (0...99).contains(id),
      !s.cfg.hss_enabled, s.solo == 0,
      let start = text.range(of: "\"cfg\":")?.upperBound,
      let end = text.range(of: ",\"crc\":", options: .backwards)?.lowerBound, start < end
    else { throw Fault("请先退出 HSS 和 SOLO") }
    let json = String(text[start..<end])
    let old = "\"ch\":\(s.cfg.ch),\"id\":\(s.cfg.id),"
    guard json.contains(old) else { throw Fault("无法读取地址") }
    return "config put " + json.replacingOccurrences(of: old, with: "\"ch\":\(ch),\"id\":\(id),")
  }
}
func isQuery(_ cmd: String) -> Bool { ["state", "config get", "step", "hss"].contains(cmd) }
func allowedCommand(_ cmd: String) -> Bool {
  guard cmd.utf8.count <= 705, cmd.utf8.allSatisfy({ $0 >= 32 && $0 <= 126 && $0 != 42 }) else {
    return false
  }
  return isQuery(cmd)
    || cmd.range(
      of:
        #"^(sync|config (get|save [1-4]|(put|replace) \{.*\})|group [A-D] ((type|add) [LSX]|remove|role [0-4])|hss (on|off)|step (0\.[13]|1\.0)|solo ([A-D]|off)|mode [A-D] (M|OFF)|set (preset [1-4]|link [+-]|apply|both|dark|[AB]only|[A-D] [-LSX] ([+-]|M|on|OFF|off|1/[0-9]{1,4}(\+0\.[1-9])?))|test ([A-D]|all))$"#,
      options: .regularExpression) != nil
}
let uptime = { ProcessInfo.processInfo.systemUptime }
final class UART {
  var fd: Int32 = -1
  private var buf = Data()
  private var seq = 0
  func closePort() {
    if fd >= 0 {
      Darwin.close(fd)
      fd = -1
    }
    buf.removeAll()
  }
  deinit { closePort() }
  func openPort() throws {
    var name = [CChar](repeating: 0, count: 256)
    let count = find_board(&name, 256)
    guard count == 1 else { throw Fault(count == 0 ? "等待方屏接入" : "检测到多个 ESP32，请只接一块") }
    fd = open_board(name)
    guard fd >= 0 else { throw Fault("USB 串口已被占用") }
  }
  func exchange(_ cmd: String, timeout: Double) throws -> Packet {
    guard allowedCommand(cmd) else { throw Fault("不支持的指令") }
    seq = max(seq + 1, Int(uptime() * 1000) % 800_000_000)
    let line = "@V24 \(seq) \(cmd)"
    guard send_uart(fd, line + " *" + crc(line) + "\n") == 0 else { throw Fault("USB 写入失败") }
    let prefix = "@V24R {\"seq\":\(seq),"
    let deadline = uptime() + timeout
    var details = [Transmission]()
    var bytes = [UInt8](repeating: 0, count: 4096)
    while uptime() < deadline {
      while let i = buf.firstIndex(of: 10) {
        let s = String(decoding: buf[..<i], as: UTF8.self)
        buf.removeSubrange(...i)
        if s.hasPrefix("@TXRF {\"seq\":\(seq),") {
          details.append(
            try JSONDecoder().decode(Transmission.self, from: Data(s.dropFirst(6).utf8)))
        }
        if s.hasPrefix(prefix) {
          let r = try Packet(
            String(s.dropFirst(6)).trimmingCharacters(in: .whitespacesAndNewlines), seq: seq,
            cmd: cmd, details: details)
          if r.err == "REPLAY" && isQuery(cmd) && seq < 990_000_000 { seq += 1_000_000 }
          return r
        }
      }
      if buf.count > 16384 { buf.removeAll() }
      let n = read_uart(fd, &bytes, 4096, 50)
      if n < 0 { throw Fault("方屏已断开") }
      if n > 0 { buf.append(contentsOf: bytes.prefix(Int(n))) }
    }
    throw Fault("串口超时 · 未重发")
  }
}

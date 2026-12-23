import Foundation

@_cdecl("onKey")
func onKeyTest(_ id: Int32) {}
func frame(_ payload: String) -> String {
  String(payload.dropLast()) + ",\"crc\":\"\(crc(payload))\"}"
}
func packet(_ body: String, _ cmd: String = "state") throws -> Packet {
  try Packet(frame(body), seq: 19, cmd: cmd)
}
let cfg = try String(contentsOfFile: "../../factory-v24.json", encoding: .utf8)
  .trimmingCharacters(in: .whitespacesAndNewlines)
let text =
  "{\"seq\":19,\"ok\":1,\"err\":\"\",\"frames\":0,\"tx\":\"\",\"locked\":0,\"solo\":0,\"output\":[3,60,60,60,60],\"cfg\":"
  + cfg + "}"
let p = try packet(text)
precondition(crc("123456789") == "cbf43926")
precondition(power(100) == "1/1024" && power(80) == "1/256" && power(57) == "1/64+0.3")
let a = try p.address(32, 99)
precondition(allowedCommand(a))
precondition(
  a == "config put "
    + cfg.replacingOccurrences(of: "\"ch\":1,\"id\":0,", with: "\"ch\":32,\"id\":99,"))
precondition((try? p.address(0, 111)) == nil)
precondition((try? Packet(frame(text) + "x", seq: 19, cmd: "state")) == nil)
precondition((try? Packet(frame(text), seq: 18, cmd: "state")) == nil)
let fire = text.replacingOccurrences(
  of: "\"frames\":0,\"tx\":\"\"", with: "\"frames\":1,\"tx\":\"D5000009\"")
precondition((try? packet(fire)) == nil)
precondition((try? packet(fire, "test A")) != nil)
precondition((try? packet(text, "test A")) == nil)
for cmd in [
  "state", "hss off", "set A - 1/1024", "set B S 1/256", "set link +", "config save 4",
  "set preset 2", "sync", "mode C OFF", "group D type L", "solo A", "test B", "step 0.1",
] { precondition(allowedCommand(cmd), cmd) }
for cmd in [
  "test", "test A\nstate", "state *deadbeef", "pref factory", "group Z type S", "step 0.7",
] { precondition(!allowedCommand(cmd)) }
print("V24 command, receipt, power and canonical address tests passed")

if CommandLine.arguments.count > 1 {
  var records = [Int: [Transmission]]()
  var checked = 0
  for line in try String(contentsOfFile: CommandLine.arguments[1], encoding: .utf8).split(
    separator: "\n")
  {
    let parts = line.split(separator: " ", maxSplits: 2)
    if parts.count < 3 || !["@TXRF", "@V24R"].contains(parts[1]) { continue }
    let body = String(parts[2])
    let obj = try JSONSerialization.jsonObject(with: Data(body.utf8)) as! [String: Any]
    let n = obj["seq"] as! Int
    if parts[1] == "@TXRF" {
      records[n, default: []].append(
        try JSONDecoder().decode(Transmission.self, from: Data(body.utf8)))
    } else {
      let cmd = body.contains("D5000009") ? "test A" : "sync"
      _ = try Packet(body, seq: n, cmd: cmd, details: records[n] ?? [])
      checked += 1
    }
  }
  print("Receipts checked:", checked)
}

// SPDX-License-Identifier: GPL-3.0-or-later
// Offline Apple CryptoKit compatibility check. Only the public dummy key is used.
import CryptoKit
import Foundation

let text = try String(contentsOfFile: "../../docs/ble-protocol.md", encoding: .utf8)
let lines = text.components(separatedBy: "\n").filter { $0.hasPrefix("{") }
precondition(lines.count == 2)
let key = SymmetricKey(data: Data(repeating: 0, count: 32))
func tag(_ string: String) -> String {
    HMAC<SHA256>.authenticationCode(for: Data(string.utf8), using: key)
        .prefix(16).map { String(format: "%02x", $0) }.joined()
}
struct Command: Decodable { let n: Int, cmd: String, mac: String }
struct Snapshot: Decodable { let ch: Int, id: Int, nonce: String, sig: String, n: Int }
let decoder = JSONDecoder()
let rx = try decoder.decode(Command.self, from: Data(lines[0].utf8))
let tx = try decoder.decode(Snapshot.self, from: Data(lines[1].utf8))
let unsigned = lines[1].components(separatedBy: ",\"sig\":\"")[0] + "}"
precondition(tx.sig == tag(unsigned))
precondition(rx.n == tx.n + 1)
let message = "RX1|\(tx.nonce)|\(rx.n)|\(tx.ch)|\(tx.id)|\(rx.cmd)"
precondition(rx.mac == tag(message))
print("PASS: Swift CryptoKit verifies both protocol examples.")

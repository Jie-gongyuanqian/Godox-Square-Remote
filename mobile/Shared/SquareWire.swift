import CryptoKit
// SPDX-License-Identifier: GPL-3.0-or-later
import Foundation

enum SquareError: LocalizedError {
    case signature, packet, key, command, transport, cancelled
    case limit(String)
    var errorDescription: String? {
        switch self {
        case .signature: return "签名不匹配，请检查设备或重新配对"
        case .packet: return "快照不完整，请重新连接"
        case .key: return "密钥无效或配对窗口已关闭"
        case .command: return "指令格式不正确"
        case .transport: return "蓝牙传输未完成"
        case .cancelled: return "操作已取消"
        case .limit(let code): return SquareWire.explain(code)
        }
    }
}
extension Data {
    var hex: String { map { String(format: "%02x", $0) }.joined() }
    init?(hex: String) {
        let bytes = Array(hex.utf8)
        guard bytes.count % 2 == 0 else { return nil }
        var result = Data()
        for i in stride(from: 0, to: bytes.count, by: 2) {
            guard let x = UInt8(String(decoding: bytes[i...i + 1], as: UTF8.self), radix: 16) else {
                return nil
            }
            result.append(x)
        }
        self = result
    }
}

struct Snapshot: Decodable, Equatable {
    var v, n, rev, frames, ch, id, step, active, solo, hss: Int
    var nonce, ack, status, err, sel, type, sig: String
    var live, out, pre, roles: [Int]
    var p: [[Int]]
    static let groups = ["A", "B", "C", "D"]
    var selection: Int { Self.groups.firstIndex(of: sel) ?? 0 }
    var channels: [Int] { (0..<4).filter { active & (1 << $0) != 0 } }
    var idText: String { id == 0 ? "OFF" : String(format: "%02d", id) }
    var stepText: String { String(format: "%d.%d", step / 10, step % 10) }
    func enabled(_ g: Int) -> Bool { out[0] & (1 << g) != 0 }
    func locked(_ g: Int) -> Bool { solo != 0 && solo != (1 << g) }
    func kind(_ g: Int) -> String { String(Array(type)[g]) }
    func cap(_ g: Int) -> Int { kind(g) == "X" ? (hss == 1 ? 40 : 100) : (kind(g) == "L" ? 70 : 80) }
    var valid: Bool {
        v == 1 && (0...2_147_483_647).contains(n) && rev >= 0 && frames >= 0 && nonce.utf8.count == 24
            && Data(hex: nonce)?.count == 12 && (ack.isEmpty || (ack.utf8.count == 16 && Data(hex: ack) != nil))
            && ["boot", "preview", "rf", "ok", "error"].contains(status) && (1...32).contains(ch)
            && (0...99).contains(id) && [1, 3, 10].contains(step) && (1...15).contains(active)
            && Self.groups.contains(sel) && (active & (1 << selection)) != 0 && [0, 1, 2, 4, 8].contains(solo)
            && (solo & active) == solo && [0, 1].contains(hss) && type.count == 4
            && type.allSatisfy { "LSX".contains($0) } && roles.count == 4
            && roles.allSatisfy { (0...4).contains($0) } && pre.count == 4
            && pre.allSatisfy { (0...100).contains($0) }
            && [out, live].allSatisfy { a in
                a.count == 5 && a[0] >= 0 && (a[0] & ~active) == 0
                    && a.dropFirst().allSatisfy { (0...100).contains($0) }
            } && p.count == 4
            && p.allSatisfy { a in
                a.count == 7 && (1...15).contains(a[0]) && a[1] >= 0 && (a[1] & ~a[0]) == 0
                    && a[2...5].allSatisfy { (0...100).contains($0) } && [0, 1].contains(a[6])
            }
    }
    static func power(_ value: Int) -> String {
        let base = "1/\(1 << ((value + 9) / 10))"
        return value % 10 == 0 ? base : base + "+0.\(10 - value % 10)"
    }

    // Mirrors V24.1 adjust(): signed tenths below full power, X uses real thirds.
    func adjusted(_ target: Int?, direction d: Int) throws -> Self {
        guard d == 1 || d == -1 else { throw SquareError.command }
        guard solo == 0 || target == selection else { throw SquareError.limit("SOLO_ACTIVE") }
        let groups = channels.filter { (target == nil || $0 == target) && enabled($0) }
        guard !groups.isEmpty else { throw SquareError.limit("OFF") }
        let x = groups.filter { kind($0) == "X" }
        let ticks = step == 1 && !x.isEmpty ? 3 : step
        func delta(_ g: Int) -> Int {
            if ticks == 10 { return -10 * d }
            let p = out[g + 1]
            var q = p - d
            while (0...100).contains(q) && ![0, 3, 7].contains(q % 10) { q -= d }
            return q - p
        }
        var common = -ticks * d
        for g in x where (0...cap(g)).contains(out[g + 1] + delta(g)) {
            common = delta(g)
            break
        }
        var result = self
        for g in groups {
            result.out[g + 1] = min(cap(g), max(0, out[g + 1] + (x.contains(g) ? delta(g) : common)))
        }
        guard result.out != out else {
            throw SquareError.limit(hss == 1 && d < 0 && !x.isEmpty ? "HSS_LIMIT" : "LIMIT")
        }
        return result
    }
}

struct WireLine {
    let bytes: Data
    let ack: String
    let number: Int
    func pieces(_ limit: Int) -> [Data] {
        guard limit > 0 else { return [] }
        return stride(from: 0, to: bytes.count, by: limit).map {
            bytes.subdata(in: $0..<min($0 + limit, bytes.count))
        }
    }
}
enum SquareWire {
    static let service = "53512401-9A84-45F8-BA1D-535111072A10"
    static let rx = "53512401-9A84-45F8-BA1D-535111072A11"
    static let tx = "53512401-9A84-45F8-BA1D-535111072A12"
    static let pair = "53512401-9A84-45F8-BA1D-535111072A13"
    static let normalName = "SquareV1"
    static let pairName = "SquareP1"
    static let unknown = "结果未知，请核对灯屏"
    static func tag(_ data: Data, key: Data) -> Data {
        Data(HMAC<SHA256>.authenticationCode(for: data, using: SymmetricKey(data: key)).prefix(16))
    }
    static func read(_ raw: Data, key: Data) throws -> Snapshot {
        let marker = Data(",\"sig\":\"".utf8)
        guard key.count == 32, raw.count <= 512, raw.suffix(3) == Data("\"}\n".utf8),
            raw.first == 123, !raw.dropLast().contains(10),
            let pos = raw.range(of: marker, options: .backwards),
            raw.distance(from: pos.upperBound, to: raw.endIndex) == 35
        else { throw SquareError.packet }
        let signature = raw[pos.upperBound...].prefix(32)
        let original = Data(raw[..<pos.lowerBound]) + Data([125])
        let expected = tag(original, key: key).hex
        guard signature.elementsEqual(expected.utf8) else { throw SquareError.signature }
        guard let state = try? JSONDecoder().decode(Snapshot.self, from: raw),
            state.valid, state.sig == expected
        else { throw SquareError.packet }
        return state
    }
    static func line(_ cmd: String, from s: Snapshot, key: Data, n: Int) throws -> WireLine {
        guard key.count == 32, n > s.n, n <= 2_147_483_647, (1...42).contains(cmd.utf8.count),
            cmd.utf8.allSatisfy({ (32...126).contains($0) && $0 != 34 && $0 != 92 })
        else { throw SquareError.command }
        let input = "RX1|\(s.nonce)|\(n)|\(s.ch)|\(s.id)|\(cmd)"
        let mac = tag(Data(input.utf8), key: key).hex
        let raw = Data("{\"n\":\(n),\"cmd\":\"\(cmd)\",\"mac\":\"\(mac)\"}\n".utf8)
        guard raw.count <= 126 else { throw SquareError.command }
        return WireLine(bytes: raw, ack: String(mac.prefix(16)), number: n)
    }
    static func explain(_ code: String) -> String {
        [
            "PROFILE_CONFLICT": "当前功率或预设超出新模板范围", "HSS_LIMIT": "HSS 下 X 组最低为 1/16",
            "HSS_PROFILE": "请先关闭 HSS 再更换模板", "SOLO_ACTIVE": "请先退出 SOLO",
            "LIMIT": "已经到达该组功率边界", "OFF": "请先开启灯组", "GROUP": "该组不可用",
            "COOLDOWN": "试闪冷却中，请稍后再试", "LAST_GROUP": "至少保留一个组",
            "BUSY_MODE": "请先退出 SOLO 和 HSS", "STEP": "步进不支持", "ADDRESS": "频道或 ID 超出范围",
            "TX_FAILED": unknown, "NVS": "保存失败，请核对灯屏", "EXPIRED": unknown,
            "DISCONNECTED": unknown, "CHECK_LIGHTS": unknown,
        ][code] ?? "板端拒绝操作（\(code)）"
    }
}

struct PairClaim {
    private let ephemeral = P256.KeyAgreement.PrivateKey()
    static let info = Data("SquareV1/Pair/1".utf8)
    var hello: Data { ephemeral.publicKey.x963Representation }
    func open(_ envelope: Data) throws -> Data {
        guard envelope.count == 125 else { throw SquareError.key }
        let peer = try P256.KeyAgreement.PublicKey(x963Representation: envelope.prefix(65))
        let secret = try ephemeral.sharedSecretFromKeyAgreement(with: peer)
        let wrapper = secret.hkdfDerivedSymmetricKey(
            using: SHA256.self, salt: envelope.prefix(65),
            sharedInfo: Self.info, outputByteCount: 32)
        let box = try AES.GCM.SealedBox(combined: envelope.dropFirst(65))
        let key = try AES.GCM.open(box, using: wrapper, authenticating: Self.info)
        guard key.count == 32 else { throw SquareError.key }
        return key
    }
    static func proof(_ nonce: String, key: Data) -> Data {
        SquareWire.tag(Data("PAIR1|\(nonce)".utf8), key: key)
    }
}

struct NotificationBuffer {
    private(set) var bytes = Data()
    mutating func clear() { bytes.removeAll(keepingCapacity: true) }
    mutating func ingest(_ chunk: Data) throws -> Data? {
        guard !chunk.isEmpty, bytes.count + chunk.count <= 512,
            !(bytes.isEmpty && chunk.first != 123),
            !(!bytes.isEmpty && chunk.first == 123),
            !chunk.dropLast().contains(10)
        else {
            clear()
            throw SquareError.packet
        }
        bytes.append(chunk)
        if bytes.last != 10 { return nil }
        defer { clear() }
        return bytes
    }
}

struct ReceiptGate {
    let ack: String
    let nonce: String
    let number: Int
    let at: TimeInterval
    enum Result: Equatable {
        case ignore, preview, syncingRF, awaitNotification, done
        case refused(String)
        case unknown
    }
    func check(
        _ state: Snapshot, afterReconnect: Bool, now: TimeInterval,
        previous: Snapshot? = nil, fromRead: Bool = false
    ) -> Result {
        guard now - at < 6 else { return .unknown }
        if afterReconnect {
            guard state.nonce != nonce, state.ack == ack, state.status == "ok" else { return .unknown }
            // Keep the same deadline until the first signed notification after re-subscription.
            return fromRead ? .awaitNotification : .done
        }
        guard state.nonce == nonce else { return .unknown }
        if state == previous && state.n < number { return .ignore }
        if state.status == "preview", state.n < number { return .preview }
        guard state.ack == ack, state.n == number else { return .unknown }
        switch state.status {
        case "preview": return .preview
        case "rf": return .syncingRF
        case "ok": return .done
        case "error": return .refused(state.err)
        default: return .unknown
        }
    }
}

extension Snapshot {
    func legalPowers(_ g: Int) -> [Int] {
        guard channels.contains(g) else { return [] }
        return (0...cap(g)).filter { kind(g) != "X" || [0, 3, 7].contains($0 % 10) }
    }
    func targetLines(_ edits: [Int: Int]) throws -> [String] {
        try edits.keys.sorted().compactMap { g -> String? in
            guard channels.contains(g), enabled(g), !locked(g), let power = edits[g],
                legalPowers(g).contains(power) else { throw SquareError.command }
            if power == out[g+1] { return nil }
            return "set \(Self.groups[g]) - \(Self.power(power))"
        }
    }
    var sceneSlot: [Int] { [active] + out + [hss] }
}

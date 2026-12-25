import CoreBluetooth
// SPDX-License-Identifier: GPL-3.0-or-later
import Foundation
import SwiftUI

// CBCentralManager and its peripherals all use the main dispatch queue.
// The sole path to RX is send(). Reconnection and recovery never enqueue writes.
final class SquareCentral: NSObject, ObservableObject, CBCentralManagerDelegate, CBPeripheralDelegate {
    enum Phase: Equatable {
        case offline, scanning, pairing, connecting, ready, collecting, sending, syncingRF
        var title: String {
            switch self {
            case .offline: return "未连接"
            case .scanning: return "正在查找"
            case .pairing: return "配对中"
            case .connecting: return "连接中"
            case .ready, .collecting: return "已连接"
            case .sending: return "正在提交"
            case .syncingRF: return "发射同步中"
            }
        }
    }
    enum Stage {
        case idle, scanning, discovering, hello, envelope, pairTX, proof, initial, afterRF,
            subscribing, live, pausing, reading, awaitingRF
    }
    @Published private(set) var phase = Phase.offline
    @Published private(set) var snapshot: Snapshot?
    @Published private(set) var preview: Snapshot?
    @Published var notice: String?
    @Published private(set) var cooling = 0
    @Published private(set) var lastRFSeconds: TimeInterval?
    var display: Snapshot? { preview ?? snapshot }
    var ready: Bool { phase == .ready && stage == .live }
    var canAdjust: Bool { ready || phase == .collecting }
    var mayRelease: Bool { gate == nil && phase != .collecting }
    var hasCredential: () -> Data? = { nil }
    var saveCredential: (Data) throws -> Void = { _ in throw SquareError.key }
    var didPair: () -> Void = {}
    #if DEBUG && targetEnvironment(simulator)
        private(set) var isFixture = false
        private(set) var fixtureWrites: [[String]] = []
    #endif
    private var stage: Stage = .idle
    private lazy var manager = CBCentralManager(delegate: self, queue: .main)
    private var peripheral: CBPeripheral?
    private var rx, tx, pair: CBCharacteristic?
    private var claim: PairClaim?
    private var candidate, signingKey: Data?
    private var gate: ReceiptGate?
    private var fragments = NotificationBuffer()
    private var linkTimer, packetTimer, collectionTimer, coolTimer: DispatchWorkItem?
    private var writes: [Data] = []
    private var withoutResponse = false
    private var waitingWrite = false
    private var gesture: PowerGesture?
    @Published private(set) var rfConfirmations = 0
    private var wakeAfterRF = false
    private var recoveredOnce = false
    private var coolUntil: TimeInterval = 0
    private let service = CBUUID(string: SquareWire.service)
    private let rxID = CBUUID(string: SquareWire.rx)
    private let txID = CBUUID(string: SquareWire.tx)
    private let pairID = CBUUID(string: SquareWire.pair)
    private var now: TimeInterval { ProcessInfo.processInfo.systemUptime }

    private func after(_ seconds: Double, _ action: @escaping (SquareCentral) -> Void) -> DispatchWorkItem {
        let work = DispatchWorkItem { [weak self] in if let self { action(self) } }
        DispatchQueue.main.asyncAfter(deadline: .now() + seconds, execute: work)
        return work
    }
    private func timeout(_ seconds: Double) {
        linkTimer?.cancel()
        linkTimer = after(seconds) { c in
            let msg = c.claim == nil ? "连接超时，请检查供电或其他设备占用" : "配对窗口已关闭，请重新长按 BOOT"
            c.stop(c.gate == nil ? msg : SquareWire.unknown)
        }
    }
    func connect(pairing: Bool = false, manual: Data? = nil) {
        guard phase == .offline else { return }
        signingKey = pairing ? nil : (manual ?? hasCredential())
        guard pairing || signingKey?.count == 32 else {
            notice = "请先配对设备"
            return
        }
        candidate = manual
        claim = pairing ? PairClaim() : nil
        notice = nil
        lastRFSeconds = nil
        snapshot = nil
        phase = pairing ? .pairing : .scanning
        stage = .scanning
        recoveredOnce = false
        timeout(pairing ? 30 : 12)
        if manager.state != .unknown { centralManagerDidUpdateState(manager) }
    }
    func release() {
        guard mayRelease else { return }
        stop(nil)
    }
    func forgetDisplay() {
        snapshot = nil
        preview = nil
    }
    private func resetParts() {
        packetTimer?.cancel()
        fragments.clear()
        writes.removeAll()
        waitingWrite = false
        tx = nil
        rx = nil
        pair = nil
    }
    private func stop(_ error: String?) {
        stage = .idle
        linkTimer?.cancel()
        collectionTimer?.cancel()
        #if DEBUG && targetEnvironment(simulator)
            if !isFixture, manager.isScanning { manager.stopScan() }
        #else
            if manager.isScanning { manager.stopScan() }
        #endif
        if let device = peripheral {
            device.delegate = nil
            manager.cancelPeripheralConnection(device)
        }
        peripheral = nil
        resetParts()
        gesture = nil
        preview = nil
        gate = nil
        claim = nil
        candidate = nil
        signingKey = nil
        wakeAfterRF = false
        phase = .offline
        notice = error
    }
    private func fail(_ message: String) { stop(gate != nil ? SquareWire.unknown : message) }
    func centralManagerDidUpdateState(_ central: CBCentralManager) {
        guard stage != .idle else { return }
        switch central.state {
        case .poweredOn:
            if stage == .scanning { central.scanForPeripherals(withServices: [service]) }
        case .unauthorized: fail("请在系统设置中允许蓝牙访问")
        case .unsupported: fail("当前设备不支持蓝牙连接")
        case .poweredOff: fail("请打开蓝牙")
        case .unknown, .resetting: break
        @unknown default: fail("蓝牙暂不可用")
        }
    }
    func centralManager(
        _ central: CBCentralManager, didDiscover p: CBPeripheral,
        advertisementData: [String: Any], rssi RSSI: NSNumber
    ) {
        guard stage == .scanning else { return }
        let name = advertisementData[CBAdvertisementDataLocalNameKey] as? String
        guard name == (claim == nil ? SquareWire.normalName : SquareWire.pairName) else { return }
        if claim == nil, candidate == nil,
            let preferred = UserDefaults.standard.string(forKey: "square.lastPeer"),
            preferred != p.identifier.uuidString
        {
            return
        }
        central.stopScan()
        peripheral = p
        p.delegate = self
        stage = .discovering
        if claim == nil { phase = .connecting }
        central.connect(p)
    }
    func centralManager(_ central: CBCentralManager, didConnect p: CBPeripheral) {
        guard p === peripheral, stage == .discovering else { return }
        p.delegate = self
        p.discoverServices([service])
    }
    func centralManager(_ central: CBCentralManager, didFailToConnect p: CBPeripheral, error: Error?) {
        if p === peripheral { fail("无法连接控光板") }
    }
    func centralManager(_ central: CBCentralManager, didDisconnectPeripheral p: CBPeripheral, error: Error?) {
        guard p === peripheral else { return }
        resetParts()
        if let gate, !wakeAfterRF, now - gate.at < 6 {
            wakeAfterRF = true
            phase = .syncingRF
            stage = .discovering
            central.connect(p)
        } else {
            fail("蓝牙连接已断开")
        }
    }
    func peripheral(_ p: CBPeripheral, didDiscoverServices error: Error?) {
        guard p === peripheral, stage == .discovering else { return }
        guard error == nil, let target = p.services?.first(where: { $0.uuid == service })
        else {
            fail("未发现 SquareV1 服务")
            return
        }
        p.discoverCharacteristics([rxID, txID, pairID], for: target)
    }
    func peripheral(_ p: CBPeripheral, didDiscoverCharacteristicsFor s: CBService, error: Error?) {
        guard p === peripheral, stage == .discovering else { return }
        guard error == nil, let chars = s.characteristics else {
            fail("读取特征失败")
            return
        }
        rx = chars.first { $0.uuid == rxID }
        tx = chars.first { $0.uuid == txID }
        pair = chars.first { $0.uuid == pairID }
        guard rx != nil, let tx else {
            fail("固件协议不匹配")
            return
        }
        if let claim {
            guard let pair, claim.hello.count <= p.maximumWriteValueLength(for: .withResponse) else {
                fail("请更新支持 BOOT 配对的固件")
                return
            }
            stage = .hello
            p.writeValue(claim.hello, for: pair, type: .withResponse)
        } else {
            stage = wakeAfterRF ? .afterRF : .initial
            p.readValue(for: tx)
        }
    }
    func peripheral(_ p: CBPeripheral, didWriteValueFor c: CBCharacteristic, error: Error?) {
        guard p === peripheral else { return }
        if error != nil {
            fail(claim == nil ? "写入失败" : "配对未完成，请重新长按 BOOT")
            return
        }
        if c.uuid == pairID && stage == .hello {
            stage = .envelope
            p.readValue(for: c)
        } else if c.uuid == pairID && stage == .proof, let candidate, let tx {
            do {
                try saveCredential(candidate)
                UserDefaults.standard.set(p.identifier.uuidString, forKey: "square.lastPeer")
                signingKey = candidate
                self.candidate = nil
                claim = nil
                stage = .initial
                p.readValue(for: tx)
                didPair()
            } catch { fail(error.localizedDescription) }
        } else if c.uuid == rxID && waitingWrite {
            waitingWrite = false
            pump()
        }
    }
    private func subscribe(_ p: CBPeripheral, _ c: CBCharacteristic) {
        stage = .subscribing
        if !wakeAfterRF {
            phase = .connecting
            timeout(6)
        }
        p.setNotifyValue(true, for: c)
    }
    func peripheral(_ p: CBPeripheral, didUpdateNotificationStateFor c: CBCharacteristic, error: Error?) {
        guard p === peripheral, c.uuid == txID else { return }
        guard error == nil else {
            fail("通知订阅失败")
            return
        }
        if stage == .pausing && !c.isNotifying {
            stage = .reading
            p.readValue(for: c)
        } else if stage == .subscribing && c.isNotifying {
            // A successful CCCD write is not yet a signed first notification.
            if fragments.bytes.isEmpty { packetTimer = after(1.0) { $0.recover() } }
        }
    }
    private func recover() {
        guard let p = peripheral, let tx, stage == .live || stage == .subscribing else { return }
        if recoveredOnce {
            fail("快照恢复失败，请重新连接")
            return
        }
        recoveredOnce = true
        packetTimer?.cancel()
        fragments.clear()
        collectionTimer?.cancel()
        gesture = nil
        if gate == nil {
            preview = nil
            phase = .connecting
            timeout(6)
        }
        // Read and Notify share one CoreBluetooth callback. Quiesce notifications first.
        stage = .pausing
        p.setNotifyValue(false, for: tx)
    }
    func peripheral(_ p: CBPeripheral, didUpdateValueFor c: CBCharacteristic, error: Error?) {
        guard p === peripheral else { return }
        if c.uuid == pairID, stage == .envelope, let claim, let tx {
            do {
                guard error == nil, let data = c.value else { throw SquareError.key }
                candidate = try claim.open(data)
                stage = .pairTX
                p.readValue(for: tx)
            } catch { fail("配对包无效，请重新长按 BOOT") }
            return
        }
        guard c.uuid == txID, stage != .pausing, stage != .awaitingRF else { return }
        guard error == nil, let data = c.value else {
            if stage == .live || stage == .subscribing { recover() } else { fail("读取状态失败") }
            return
        }
        do {
            if stage == .pairTX, let candidate, let pair {
                let s = try SquareWire.read(data, key: candidate)
                stage = .proof
                p.writeValue(PairClaim.proof(s.nonce, key: candidate), for: pair, type: .withResponse)
                return
            }
            guard let signingKey else { throw SquareError.key }
            if stage == .live || stage == .subscribing {
                packetTimer?.cancel()
                guard let raw = try fragments.ingest(data) else {
                    packetTimer = after(0.45) { $0.recover() }
                    return
                }
                let s = try SquareWire.read(raw, key: signingKey)
                receive(s, read: false)
            } else if [.initial, .afterRF, .reading].contains(stage) {
                let s = try SquareWire.read(data, key: signingKey)
                if stage == .initial, candidate != nil {
                    try saveCredential(signingKey)
                    UserDefaults.standard.set(p.identifier.uuidString, forKey: "square.lastPeer")
                    candidate = nil
                    didPair()
                }
                receive(s, read: true)
            }
        } catch {
            if stage == .live || stage == .subscribing {
                recover()
            } else {
                fail(error.localizedDescription)
            }
        }
    }
    private func receive(_ s: Snapshot, read: Bool) {
        if let gate {
            // A duplicate snapshot for the last committed sequence is not an ACK.
            let receivedAt = now
            switch gate.check(
                s, afterReconnect: wakeAfterRF, now: receivedAt, previous: read ? nil : snapshot, fromRead: read
            ) {
            case .ignore: return
            case .preview:
                if preview == nil { preview = s }
                if read {
                    // A complete read during a burst must not turn controls back on.
                    stage = .live
                    if let p = peripheral, let tx { p.setNotifyValue(true, for: tx) }
                }
                return
            case .syncingRF:
                preview = s
                phase = .syncingRF
                stage = .awaitingRF
                writes.removeAll()
                return
            case .unknown:
                stop(SquareWire.unknown)
                return
            case .refused(let code): notice = SquareWire.explain(code)
            case .awaitNotification:
                guard let p = peripheral, let tx else { fail(SquareWire.unknown); return }
                snapshot = s
                preview = nil
                subscribe(p, tx)
                return
            case .done:
                if wakeAfterRF {
                    let seconds = receivedAt - gate.at
                    lastRFSeconds = seconds
                    rfConfirmations += 1
                    #if DEBUG
                        // Diagnostic samples only. No commands, credentials, device IDs, or timestamps.
                        let prefs = UserDefaults.standard
                        let key = "square.rfMilliseconds"
                        let samples = prefs.array(forKey: key) as? [Int] ?? []
                        prefs.set(Array(samples.suffix(19)) + [Int((seconds * 1000).rounded())], forKey: key)
                    #endif
                }
            }
            self.gate = nil
            linkTimer?.cancel()
            wakeAfterRF = false
            preview = nil
            writes.removeAll()
            if !read { phase = .ready }
        } else {
            guard !["rf", "preview"].contains(s.status) else {
                fail(SquareWire.unknown)
                return
            }
        }
        snapshot = s
        if !read {
            recoveredOnce = false
            if stage == .subscribing {
                linkTimer?.cancel()
                stage = .live
                phase = .ready
            }
        }
        if read, let p = peripheral, let tx { subscribe(p, tx) }
    }

    func canEdit(_ group: Int?) -> Bool {
        ready || (phase == .collecting && gesture?.group == group)
    }
    private func previewChange(_ input: PowerGesture) {
        collectionTimer?.cancel()
        notice = nil
        gesture = input
        preview = input.preview
        phase = .collecting
        if !input.holding { scheduleCommit() }
    }
    @discardableResult func adjust(group: Int?, direction: Int) -> Bool {
        guard canEdit(group), let baseline = snapshot, gesture?.holding != true else { return false }
        var next = gesture ?? PowerGesture(baseline, group)
        do {
            try next.nudge(direction, at: now)
            previewChange(next)
            return true
        } catch {
            if gesture != nil { finishDrag() }
            else {
                // Wrist limits already play retry. Reserve failure for genuine errors.
                #if os(watchOS)
                    if case SquareError.limit(let code) = error, code == "LIMIT" || code == "HSS_LIMIT" {
                        return false
                    }
                #endif
                notice = error.localizedDescription
            }
            return false
        }
    }
    func drag(group: Int?, reference: Int, fraction: Double) {
        guard canEdit(group), let baseline = snapshot else { return }
        var next = gesture ?? PowerGesture(baseline, group)
        do {
            try next.drag(fraction, reference: reference)
            previewChange(next)
        } catch { notice = error.localizedDescription }
    }
    func finishDrag() {
        guard phase == .collecting, var current = gesture else { return }
        current.end(at: now)
        previewChange(current)
    }
    private func scheduleCommit() {
        guard let end = gesture?.deadline else { return }
        collectionTimer = after(max(0, end - now)) { me in
            guard me.phase == .collecting, let final = me.gesture, !final.holding else { return }
            if !final.ready(at: me.now) { me.scheduleCommit(); return }
            me.gesture = nil
            me.phase = .ready
            guard me.snapshot == final.origin, !final.commands.isEmpty else {
                me.preview = nil
                return
            }
            me.send(final.commands)
        }
    }
    func command(_ command: String) {
        guard ready, !command.hasPrefix("test") else { return }
        send([command])
    }
    func testConfirmed(group: Int) {
        guard ready, now >= coolUntil, let s = snapshot, s.channels.contains(group),
            s.enabled(group), !s.locked(group)
        else { return }
        coolUntil = now + 4
        tick()
        send(["test \(Snapshot.groups[group])"])
    }
    private func tick() {
        cooling = max(0, Int(ceil(coolUntil - now)))
        if cooling > 0 { coolTimer = after(0.2) { $0.tick() } }
    }
    private func send(_ commands: [String]) {
        #if DEBUG && targetEnvironment(simulator)
            if isFixture { simulateControl(commands); return }
        #endif
        guard ready, gate == nil, !commands.isEmpty, let state = snapshot,
            let p = peripheral, let signingKey
        else { return }
        do {
            let lines = try commands.enumerated().map {
                try SquareWire.line($0.element, from: state, key: signingKey, n: state.n + 1 + $0.offset)
            }
            withoutResponse = lines.count > 1
            let size = p.maximumWriteValueLength(for: withoutResponse ? .withoutResponse : .withResponse)
            guard let last = lines.last, size > 0 else { throw SquareError.transport }
            writes = lines.flatMap { $0.pieces(size) }
            gate = ReceiptGate(ack: last.ack, nonce: state.nonce, number: last.number, at: now)
            phase = .sending
            notice = nil
            timeout(6)
            pump()
        } catch {
            preview = nil
            notice = error.localizedDescription
        }
    }
    private func pump() {
        guard gate != nil, stage == .live, let p = peripheral, let rx, !waitingWrite else { return }
        while !writes.isEmpty {
            if withoutResponse && !p.canSendWriteWithoutResponse { return }
            waitingWrite = !withoutResponse
            p.writeValue(
                writes.removeFirst(), for: rx, type: withoutResponse ? .withoutResponse : .withResponse)
            if waitingWrite { return }
        }
    }
    func peripheralIsReady(toSendWriteWithoutResponse p: CBPeripheral) {
        if p === peripheral && withoutResponse { pump() }
    }
}

extension SquareCentral {
    func cancelHeldDrag() {
        if gesture?.holding == true { cancelUnsentAdjustment() }
    }
    func cancelUnsentAdjustment() {
        guard phase == .collecting else { return }
        collectionTimer?.cancel()
        gesture = nil
        preview = nil
        phase = .ready
    }
    #if DEBUG && targetEnvironment(simulator)
        func loadFixture() {
            isFixture = true
            notice = nil
            // Opt-in screenshot fixture only. No central or peripheral is created.
            snapshot = Snapshot(
                v: 1, n: 0, rev: 0, frames: 0, ch: 10, id: 7, step: 10, active: 3, solo: 0, hss: 0,
                nonce: String(repeating: "0", count: 24), ack: "", status: "boot", err: "", sel: "A",
                type: "XSSS", sig: "", live: [3, 60, 60, 60, 60], out: [3, 60, 60, 60, 60], pre: [0, 0, 0, 0],
                roles: [0, 0, 0, 0],
                p: [
                    [3, 3, 60, 60, 60, 60, 0], [1, 1, 50, 60, 60, 60, 0], [7, 7, 50, 60, 60, 60, 0],
                    [15, 15, 60, 60, 60, 60, 0],
                ])
            if ProcessInfo.processInfo.arguments.contains("-FourGroups") {
                snapshot?.active = 15
                snapshot?.out = [15, 60, 50, 70, 40]
                snapshot?.live = [15, 60, 50, 70, 40]
                snapshot?.type = "XSLS"
            }
            stage = .live
            phase = .ready
        }
    #endif
}

#if DEBUG && targetEnvironment(simulator)
    // Opt-in UI tests never create a BLE central, access the board or send RX.
    extension SquareCentral {
        private func simulateControl(_ commands: [String]) {
            guard ready, var s = snapshot, let last = commands.last else { return }
            fixtureWrites.append(commands)
            let parts = last.split(separator: " ").map(String.init)
            let g = s.selection
            switch parts.first {
            case "select": s.sel = parts[1]
            case "addr":
                s.ch = Int(parts[1]) ?? s.ch
                s.id = Int(parts[2]) ?? s.id
            case "config":
                s.p[(Int(parts[2]) ?? 1)-1] = s.sceneSlot
            case "test": break
            case "mode":
                s.out[0] ^= 1 << (Snapshot.groups.firstIndex(of: parts[1]) ?? g)
                s.live = s.out
            case "step": s.step = Int(((Double(parts[1]) ?? 1) * 10).rounded())
            case "solo":
                s.solo = parts[1] == "off" ? 0 : 1 << g
                s.out = s.live
                if s.solo != 0 { s.out[0] = s.solo }
            case "set" where parts[1] == "preset":
                let slot = s.p[(Int(parts[2]) ?? 1) - 1]
                s.solo = 0
                s.active = slot[0]
                s.out = Array(slot[1...5])
                s.live = s.out
                s.sel = "A"
                s.hss = slot[6]
            case "set":
                if let preview { s.out = preview.out }
                else {
                    for cmd in commands {
                        let args = cmd.split(separator: " ").map(String.init)
                        if let j = Snapshot.groups.firstIndex(of: args[1]),
                           let raw = s.legalPowers(j).first(where: { Snapshot.power($0) == args.last }) {
                            s.out[j+1] = raw
                        }
                    }
                }
                if s.solo == 0 { s.live = s.out }
            default: break
            }
            let local = ["step","select","config","addr"].contains(parts[0])
            notice = nil
            preview = s
            phase = local ? .sending : .syncingRF
            let delay = local ? 0.06 : 0.45
            linkTimer = after(delay) { c in
                c.snapshot = s
                if !local { c.rfConfirmations += 1 }
                c.preview = nil
                c.phase = .ready
            }
        }
    }
#endif

extension SquareCentral {
    // All target lines are prepared from one authenticated state. No implicit
    // enable, no preset writes, no retries when the board drops the connection.
    func applyTargets(_ edits: [Int: Int], baseline: Snapshot) {
        guard ready, snapshot == baseline else { notice = "状态已变化，请重新选择功率"; return }
        do {
            let lines = try baseline.targetLines(edits)
            if !lines.isEmpty { send(lines) }
        } catch { notice = error.localizedDescription }
    }
}

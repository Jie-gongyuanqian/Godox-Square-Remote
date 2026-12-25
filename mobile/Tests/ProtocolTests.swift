import CryptoKit
import XCTest

@testable import SquareLightMobile

final class ProtocolTests: XCTestCase {
    private let key = Data(repeating: 0, count: 32)
    private let raw = Data(
        (#"{"v":1,"nonce":"000000000000000000000000","n":0,"rev":0,"ack":"","status":"boot","err":"","frames":0,"ch":11,"id":7,"sel":"A","step":10,"type":"XSSS","active":3,"live":[3,60,60,60,60],"out":[3,60,60,60,60],"solo":0,"hss":0,"pre":[0,0,0,0],"roles":[0,0,0,0],"p":[[1,1,50,60,60,60,0],[3,3,50,60,60,60,0],[7,7,50,60,60,60,0],[15,15,60,60,60,60,0]],"sig":"16ed0d6b253820a07b1fb82c625d7dfa"}"#
            + "\n").utf8)
    private func state() throws -> Snapshot { try SquareWire.read(raw, key: key) }
    func testTapBurstProducesOneAbsoluteCommandAfter400ms() throws {
        var p = PowerGesture(try state(), 0)
        try p.nudge(1, at: 0)
        try p.nudge(1, at: 0.28)
        try p.nudge(-1, at: 0.60)
        XCTAssertFalse(p.ready(at: 0.999))
        XCTAssertTrue(p.ready(at: 1.0))
        XCTAssertEqual(p.commands, ["set A - 1/32"])
    }
    func testHoldDoesNotArmTimerAndNoOpIsSilent() throws {
        var p = PowerGesture(try state(), 0)
        try p.drag(0.82, reference: 0)
        XCTAssertFalse(p.ready(at: 20))
        try p.drag(0.4, reference: 0)
        p.end(at: 30)
        XCTAssertTrue(p.ready(at: 30.401))
        XCTAssertTrue(p.commands.isEmpty)
        try p.drag(0, reference: 0)
        XCTAssertFalse(p.ready(at: 90))
        XCTAssertEqual(p.commands, ["set A - 1/1024"])
    }
    func testSliderLimitsAndSteps() throws {
        var s = try state()
        s.step = 1
        for (types, cap) in [("LSSS",70), ("SSSS",80), ("XSSS",100)] {
            s.type = types
            var p = PowerGesture(s, 0)
            try p.drag(-3, reference: 0)
            XCTAssertEqual(p.preview.out[1], cap)
            try p.drag(2, reference: 0)
            XCTAssertEqual(p.preview.out[1], 0)
            try p.drag(0.428, reference: 0)
            XCTAssertTrue(s.legalPowers(0).contains(p.preview.out[1]))
        }
        s.hss = 1
        s.out[1] = 30
        var p = PowerGesture(s, 0)
        try p.drag(0, reference: 0)
        XCTAssertEqual(p.commands, ["set A - 1/16"])
    }
    func testAllUsesNetAndReversesAtLimit() throws {
        var s = try state()
        s.out[1] = 0
        var p = PowerGesture(s, nil)
        try p.nudge(1, at: 1)
        try p.nudge(-1, at: 1.2)
        XCTAssertTrue(p.commands.isEmpty)
        XCTAssertEqual(p.preview.out, s.out)
        try p.nudge(1, at: 1.4)
        try p.nudge(1, at: 1.6)
        XCTAssertEqual(p.commands, ["set link +", "set link +"])
    }
    func testNameContextCompatibilityAndCoding() throws {
        let n = PresetNames().renamed(1, "  双灯主光  ").renamed(3, "单灯勾边")
        let wire = try PropertyListSerialization.data(fromPropertyList: n.payload, format: .binary, options: 0)
        let restored = try XCTUnwrap(PropertyListSerialization.propertyList(from: wire, format: nil) as? [String:Any])
        XCTAssertEqual(PresetNames(context: restored),n)
        XCTAssertEqual(try JSONDecoder().decode(PresetNames.self,from: JSONEncoder().encode(n)), n)
        XCTAssertEqual(n.label(1), "双灯主光")
        XCTAssertEqual(n.label(2), "P2")
        XCTAssertEqual(PresetNames(context: [:]), PresetNames())
        XCTAssertNil(PresetNames(context: ["names":["oops"]]))
        XCTAssertEqual(n.renamed(2, String(repeating: "光", count: 20)).slots[1].count,12)
    }
    #if targetEnvironment(simulator) && DEBUG
    @MainActor func testPageChangeCancelsOnlyHeldDragAndKeepsFinalTapBurst() async throws {
        let r = SquareCentral()
        r.loadFixture()
        r.drag(group: 0, reference: 0, fraction: 1)
        r.cancelHeldDrag()
        XCTAssertTrue(r.ready)
        XCTAssertTrue(r.adjust(group: 0, direction: 1))
        XCTAssertFalse(r.adjust(group: 1, direction: 1))
        try await Task.sleep(nanoseconds: 210_000_000)
        XCTAssertTrue(r.adjust(group: 0, direction: 1))
        r.cancelHeldDrag()
        try await Task.sleep(nanoseconds: 250_000_000)
        XCTAssertTrue(r.fixtureWrites.isEmpty)
        try await Task.sleep(nanoseconds: 240_000_000)
        XCTAssertEqual(r.fixtureWrites, [["set A - 1/16"]])
        XCTAssertFalse(r.ready)
    }
    @MainActor func testCentralCoalescesAndCancelsWithoutPlayback() async throws {
        let r = SquareCentral()
        r.loadFixture()
        r.adjust(group: 0, direction: 1)
        r.cancelUnsentAdjustment()
        r.drag(group: 1, reference: 1, fraction: 0.85)
        try await Task.sleep(nanoseconds: 470_000_000)
        XCTAssertTrue(r.fixtureWrites.isEmpty)
        r.drag(group: 1, reference: 1, fraction: 0.5)
        r.finishDrag()
        try await Task.sleep(nanoseconds: 180_000_000)
        XCTAssertTrue(r.fixtureWrites.isEmpty)
        try await Task.sleep(nanoseconds: 340_000_000)
        XCTAssertEqual(r.fixtureWrites, [["set B - 1/16"]])
        XCTAssertFalse(r.canAdjust)
        r.adjust(group: 1, direction: 1)
        try await Task.sleep(nanoseconds: 510_000_000)
        XCTAssertEqual(r.fixtureWrites.count, 1)
        XCTAssertTrue(r.ready)
    }
    #endif
    func testPreciseTargetsRespectTemplatesAndHSS() throws {
        var s = try state()
        XCTAssertEqual(s.legalPowers(0).count, 31)
        XCTAssertEqual(s.legalPowers(1).count, 81)
        XCTAssertTrue(s.legalPowers(0).contains(97))
        XCTAssertFalse(s.legalPowers(0).contains(98))
        XCTAssertEqual(try s.targetLines([0: 30]), ["set A - 1/8"])
        XCTAssertEqual(try s.targetLines([0: 60]), [])
        XCTAssertEqual(try s.targetLines([0: 57, 1: 79]), ["set A - 1/64+0.3", "set B - 1/256+0.1"])
        s.hss = 1
        XCTAssertEqual(s.legalPowers(0).last, 40)
        XCTAssertThrowsError(try s.targetLines([0: 43]))
        s.type = "LSSS"
        XCTAssertEqual(s.legalPowers(0).last, 70)
    }
    func testPresetDraftHonorsMasksAndSolo() throws {
        var s = try state()
        XCTAssertEqual(s.sceneSlot, [3, 3, 60, 60, 60, 60, 0])
        XCTAssertThrowsError(try s.targetLines([2: 50]))
        s.solo = 1
        XCTAssertThrowsError(try s.targetLines([1: 50]))
        s.solo = 0
        s.out[0] = 2
        XCTAssertThrowsError(try s.targetLines([0: 50]))
    }
    func testSignedTXExactBytes() throws {
        let s = try state()
        XCTAssertEqual(s.sig, "16ed0d6b253820a07b1fb82c625d7dfa")
        XCTAssertEqual(s.out, [3, 60, 60, 60, 60])
        XCTAssertEqual(s.channels, [0, 1])
        XCTAssertEqual(s.p.count, 4)
    }
    func testSignedRXExactBytes() throws {
        let line = try SquareWire.line("set A - 1/32", from: state(), key: key, n: 1)
        XCTAssertEqual(line.ack, "ff1eef6e859545da")
        XCTAssertEqual(
            String(decoding: line.bytes, as: UTF8.self),
            #"{"n":1,"cmd":"set A - 1/32","mac":"ff1eef6e859545da8cac34fe83638f49"}"# + "\n")
        XCTAssertLessThanOrEqual(line.bytes.count, 126)
    }
    func testAlteredSnapshotRejected() throws {
        var data = raw
        data[35] ^= 1
        XCTAssertThrowsError(try SquareWire.read(data, key: key))
        XCTAssertThrowsError(try SquareWire.read(raw, key: Data(repeating: 1, count: 32)))
        XCTAssertThrowsError(try SquareWire.read(raw.dropLast(), key: key))
        XCTAssertThrowsError(try SquareWire.read(raw + raw, key: key))
    }
    func testRXLineRules() throws {
        let s = try state()
        for cmd in ["test A\nstate", "", String(repeating: "x", count: 43), "state\"", "状态", "x\\y"] {
            XCTAssertThrowsError(try SquareWire.line(cmd, from: s, key: key, n: 1))
        }
        for seq in [-1, 0, 2_147_483_648] {
            XCTAssertThrowsError(try SquareWire.line("state", from: s, key: key, n: seq))
        }
        let line = try SquareWire.line(String(repeating: "x", count: 42), from: s, key: key, n: 2_147_483_647)
        for count in [1, 20, 63, 126, 197] {
            let parts = line.pieces(count)
            XCTAssertEqual(parts.reduce(Data(), +), line.bytes)
            XCTAssertTrue(parts.allSatisfy { $0.count <= count })
            XCTAssertFalse(parts.dropLast().contains { $0.contains(10) })
        }
    }
    func testNotifyAtEveryMTU() throws {
        for size in 20...197 {
            var b = NotificationBuffer()
            for i in stride(from: 0, to: raw.count, by: size) {
                let end = min(raw.count, i + size)
                let result = try b.ingest(raw.subdata(in: i..<end))
                if end == raw.count { XCTAssertEqual(result, raw) } else { XCTAssertNil(result) }
            }
            XCTAssertTrue(b.bytes.isEmpty)
        }
    }
    func testGapAndDisconnectClearBuffer() throws {
        var b = NotificationBuffer()
        XCTAssertNil(try b.ingest(raw.prefix(20)))
        let incomplete = try XCTUnwrap(b.ingest(raw.suffix(30)))
        XCTAssertThrowsError(try SquareWire.read(incomplete, key: key))
        XCTAssertNil(try b.ingest(raw.prefix(20)))
        XCTAssertThrowsError(try b.ingest(raw))
        XCTAssertNil(try b.ingest(raw.prefix(20)))
        b.clear()
        XCTAssertThrowsError(try b.ingest(raw.suffix(20)))
        XCTAssertEqual(try b.ingest(raw), raw)
    }
    func testRFReconnectOnlyAcceptsNewSignedSessionAndMatchingAck() throws {
        var s = try state()
        let gate = ReceiptGate(ack: "ff1eef6e859545da", nonce: s.nonce, number: 1, at: 5)
        s.ack = gate.ack
        s.n = 1
        s.status = "preview"
        XCTAssertEqual(gate.check(s, afterReconnect: false, now: 5.1), .preview)
        s.status = "rf"
        XCTAssertEqual(gate.check(s, afterReconnect: false, now: 5.2), .syncingRF)
        s.status = "ok"
        s.n = 0
        XCTAssertEqual(gate.check(s, afterReconnect: true, now: 6), .unknown)
        s.nonce = String(repeating: "1", count: 24)
        XCTAssertEqual(gate.check(s, afterReconnect: true, now: 7.2), .done)
        XCTAssertEqual(gate.check(s, afterReconnect: true, now: 11), .unknown)
        s.status = "boot"
        XCTAssertEqual(gate.check(s, afterReconnect: true, now: 8), .unknown)
        s.ack = ""
        s.status = "ok"
        XCTAssertEqual(gate.check(s, afterReconnect: true, now: 8), .unknown)
    }
    func testReconnectKeepsOriginalDeadlineUntilSignedSubscription() throws {
        var s = try state()
        let gate = ReceiptGate(ack: "0011223344556677", nonce: s.nonce, number: 1, at: 5)
        s.nonce = String(repeating: "2", count: 24)
        s.ack = gate.ack
        s.status = "ok"
        XCTAssertEqual(gate.check(s, afterReconnect: true, now: 7, fromRead: true), .awaitNotification)
        XCTAssertEqual(gate.check(s, afterReconnect: true, now: 7.25, previous: s), .done)
        XCTAssertEqual(gate.check(s, afterReconnect: true, now: 11, previous: s), .unknown)
        s.ack = ""
        XCTAssertEqual(gate.check(s, afterReconnect: true, now: 7.3), .unknown)
    }
    func testEarlierPreviewCannotConfirmBurst() throws {
        var s = try state()
        let gate = ReceiptGate(ack: "0011223344556677", nonce: s.nonce, number: 3, at: 0)
        s.status = "preview"
        s.n = 1
        XCTAssertEqual(gate.check(s, afterReconnect: false, now: 0.2), .preview)
        s.status = "ok"
        XCTAssertEqual(gate.check(s, afterReconnect: false, now: 0.2), .unknown)
        s.n = 3
        s.ack = gate.ack
        s.status = "error"
        s.err = "LIMIT"
        XCTAssertEqual(gate.check(s, afterReconnect: false, now: 0.3), .refused("LIMIT"))
    }
    func testPairEnvelope() throws {
        let claim = PairClaim()
        let board = P256.KeyAgreement.PrivateKey()
        let pub = board.publicKey.x963Representation
        let peer = try P256.KeyAgreement.PublicKey(x963Representation: claim.hello)
        let shared = try board.sharedSecretFromKeyAgreement(with: peer)
        let wrap = shared.hkdfDerivedSymmetricKey(
            using: SHA256.self, salt: pub,
            sharedInfo: Data("SquareV1/Pair/1".utf8), outputByteCount: 32)
        let sealed = try AES.GCM.seal(key, using: wrap, authenticating: PairClaim.info)
        var bytes = pub + (try XCTUnwrap(sealed.combined))
        XCTAssertEqual(bytes.count, 125)
        XCTAssertEqual(try claim.open(bytes), key)
        XCTAssertThrowsError(try PairClaim().open(bytes))
        bytes[79] ^= 1
        XCTAssertThrowsError(try claim.open(bytes))
        XCTAssertThrowsError(try claim.open(Data()))
        XCTAssertEqual(
            PairClaim.proof(String(repeating: "0", count: 24), key: key).hex, "fa5f30fd71efdd858e580f3d50e41b06"
        )
    }
    func testTemplatesAndAll() throws {
        var s = try state()
        s.step = 1
        s = try s.adjusted(nil, direction: 1)
        XCTAssertEqual(s.out, [3, 57, 57, 60, 60])
        XCTAssertEqual(Snapshot.power(57), "1/64+0.3")
        s = try s.adjusted(nil, direction: 1)
        XCTAssertEqual(s.out, [3, 53, 53, 60, 60])
        s = try s.adjusted(1, direction: -1)
        XCTAssertEqual(s.out[2], 54)
        s.hss = 1
        s.out[1] = 40
        XCTAssertThrowsError(try s.adjusted(0, direction: -1))
        XCTAssertEqual(s.cap(0), 40)
        XCTAssertEqual(Snapshot.power(100), "1/1024")
    }
    func testSoloMuteAndGuards() throws {
        var s = try state()
        s.solo = 1
        s.out[0] = 1
        XCTAssertThrowsError(try s.adjusted(nil, direction: 1))
        XCTAssertThrowsError(try s.adjusted(1, direction: 1))
        XCTAssertEqual(try s.adjusted(0, direction: 1).out[1], 50)
        s.solo = 0
        XCTAssertEqual(try s.adjusted(nil, direction: 1).out[2], 60)
        s.out = []
        XCTAssertFalse(s.valid)
    }
    func testDelayedFirstSubscriptionCannotConsumePendingReceipt() throws {
        let previous = try state()
        let gate = ReceiptGate(ack: "ff1eef6e859545da", nonce: previous.nonce, number: 1, at: 0)
        XCTAssertEqual(gate.check(previous, afterReconnect: false, now: 0.2, previous: previous), .ignore)
        XCTAssertEqual(gate.check(previous, afterReconnect: true, now: 0.2, previous: previous), .unknown)
        var confirmed = previous
        confirmed.status = "ok"
        confirmed.n = 1
        confirmed.ack = gate.ack
        XCTAssertEqual(gate.check(confirmed, afterReconnect: false, now: 0.4, previous: previous), .done)
    }
}

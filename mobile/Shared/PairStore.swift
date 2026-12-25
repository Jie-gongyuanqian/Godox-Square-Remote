import Foundation
import Security
import SwiftUI
import WatchConnectivity

enum LocalSecret {
    enum Failure: LocalizedError {
        case locked
        var errorDescription: String? { "钥匙串不可用，请解锁设备后重试" }
    }
    private static var query: [String: Any] {
        [
            kSecClass as String: kSecClassGenericPassword,
            kSecAttrService as String: "org.squareremote.squarev1",
            kSecAttrAccount as String: "board.v1",
            kSecAttrSynchronizable as String: false,
        ]
    }
    static func load() throws -> Data? {
        var q = query
        q[kSecReturnData as String] = true
        q[kSecMatchLimit as String] = kSecMatchLimitOne
        var item: CFTypeRef?
        let code = SecItemCopyMatching(q as CFDictionary, &item)
        if code == errSecItemNotFound { return nil }
        guard code == errSecSuccess, let bytes = item as? Data, bytes.count == 32 else { throw Failure.locked }
        return bytes
    }
    static func save(_ bytes: Data?) throws {
        if let bytes {
            guard bytes.count == 32 else { throw SquareError.key }
            let values: [String: Any] = [
                kSecValueData as String: bytes,
                kSecAttrAccessible as String: kSecAttrAccessibleAfterFirstUnlockThisDeviceOnly,
            ]
            var status = SecItemUpdate(query as CFDictionary, values as CFDictionary)
            if status == errSecItemNotFound {
                status = SecItemAdd(query.merging(values) { _, new in new } as CFDictionary, nil)
            }
            guard status == errSecSuccess else { throw Failure.locked }
        } else {
            let status = SecItemDelete(query as CFDictionary)
            guard status == errSecSuccess || status == errSecItemNotFound else { throw Failure.locked }
        }
        guard try load() == bytes else { throw Failure.locked }
    }
}

// WC delegates may be on a background queue. Only mutate UI and the key on main.
final class PairStore: NSObject, ObservableObject, WCSessionDelegate {
    @Published private(set) var hasKey = false
    @Published private(set) var names = PresetNames()
    @Published private(set) var credentialRevision = 0
    private let namesID = "square.presetNames"
    private func storeNames(_ value: PresetNames) {
        guard value != names else { return }
        names = value
        UserDefaults.standard.set(value.slots, forKey: namesID)
    }
    #if DEBUG && targetEnvironment(simulator)
        func loadExampleNames() { names = PresetNames(["双灯主光", "单灯勾边", "逆光", ""]) }
    #endif
    @Published private(set) var message = "等待设备连接"
    @Published private(set) var revision = ""
    private(set) var key: Data?
    private var readOK = false
    private var session: WCSession?
    private let revisionID = "square.pairRevision"
    private let epochID = "square.epoch"
    private var epoch: Double { UserDefaults.standard.double(forKey: epochID) }

    override init() {
        super.init()
        reload()
        revision = UserDefaults.standard.string(forKey: revisionID) ?? ""
        if WCSession.isSupported() {
            session = .default
            session?.delegate = self
            session?.activate()
        } else {
            message = "此设备不支持手表通信"
        }
    }
    private func reload() {
        do {
            let recovered = try LocalSecret.load()
            if !readOK || key != recovered {
                names = recovered == nil ? PresetNames() : PresetNames(UserDefaults.standard.stringArray(forKey: namesID) ?? [])
            }
            key = recovered
            hasKey = key != nil
            readOK = true
        } catch {
            readOK = false
            message = error.localizedDescription
        }
    }
    #if os(iOS)
        func replace(_ newKey: Data?) throws {
            try LocalSecret.save(newKey)
            if key != newKey || newKey == nil { storeNames(PresetNames()) }
            key = newKey
            readOK = true
            hasKey = key != nil
            bumpRevision()
        }
        func rename(_ k: Int, to name: String) {
            #if DEBUG && targetEnvironment(simulator)
                if CommandLine.arguments.contains("-PanelFixture") {
                    names = names.renamed(k, name)
                    return
                }
            #endif
            guard readOK, hasKey else { message = "请先配对"; return }
            let next = names.renamed(k, name)
            guard next != names else { publish(); return }
            storeNames(next)
            bumpRevision()
        }
        func repush() {
            reload()
            guard readOK, !revision.isEmpty else { refresh(); return }
            // Force a fresh receipt even if the names have not changed.
            bumpRevision()
            if session?.activationState != .activated { session?.activate() }
        }
        private func bumpRevision() {
            UserDefaults.standard.set(max(epoch + 1, Date().timeIntervalSince1970 * 1000), forKey: epochID)
            revision = UUID().uuidString
            UserDefaults.standard.set(revision, forKey: revisionID)
            publish()
        }
        private var payload: [String: Any] {
            guard readOK, !revision.isEmpty else { return [:] }
            var context: [String: Any] = ["v": 1, "revision": revision, "epoch": epoch, "forget": key == nil]
            if let key { context["credential"] = key }
            return context.merging(names.payload) { _, new in new }
        }
        private func receipt(_ context: [String: Any]) {
            guard !revision.isEmpty, context["received"] as? String == revision else { return }
            if !hasKey { message = "手表已清除密钥与预设名" }
            else if context["namesOK"] as? Bool == true { message = "密钥与预设名已同步" }
            else { message = "密钥已接收，等待名称确认" }
        }
        private func publish() {
            guard readOK, !revision.isEmpty else {
                if readOK { message = "配对后自动同步" }
                return
            }
            guard let session, session.activationState == .activated else {
                message = "等待手表通信就绪"
                return
            }
            guard session.isPaired else {
                message = "尚未配对 Apple Watch"
                return
            }
            do {
                try session.updateApplicationContext(payload)
                if session.receivedApplicationContext["received"] as? String == revision {
                    receipt(session.receivedApplicationContext)
                } else {
                    message = "密钥与预设名待手表确认"
                }
            } catch { message = session.isWatchAppInstalled ? "同步暂未完成，请稍后重试" : "等待手表 App 启动" }
        }
        // Application context is durable. A foreground watch can also pull the
        // latest revision immediately when installation state is still propagating.
        func session(
            _ session: WCSession, didReceiveMessage request: [String: Any],
            replyHandler: @escaping ([String: Any]) -> Void
        ) {
            DispatchQueue.main.async {
                if request["pull"] as? Int == 1 {
                    self.reload()
                    replyHandler(self.payload)
                } else if let id = request["received"] as? String, id == self.revision {
                    self.receipt(request)
                    replyHandler(["ok": true])
                } else {
                    replyHandler([:])
                }
            }
        }
        func sessionWatchStateDidChange(_ session: WCSession) {
            DispatchQueue.main.async { self.refresh() }
        }
        func sessionDidBecomeInactive(_ session: WCSession) {}
        func sessionDidDeactivate(_ session: WCSession) { session.activate() }
    #else
        private func accept(_ context: [String: Any]) {
            guard context["v"] as? Int == 1, let id = context["revision"] as? String, !id.isEmpty,
                let forget = context["forget"] as? Bool
            else {
                if readOK { message = hasKey ? "密钥已保存" : "请先在 iPhone 上配对" }
                return
            }
            guard let issued = context["epoch"] as? Double, issued >= epoch else { return }
            guard let titles = PresetNames(context: context) else { message = "预设名格式无效"; return }
            let data = context["credential"] as? Data
            guard forget ? data == nil : data?.count == 32 else {
                message = "同步数据无效"
                return
            }
            do {
                if key != data || !readOK {
                    try LocalSecret.save(data)
                    credentialRevision += 1
                    key = data
                    hasKey = data != nil
                    readOK = true
                }
                storeNames(forget ? PresetNames() : titles)
                if revision != id {
                    revision = id
                    UserDefaults.standard.set(id, forKey: revisionID)
                    UserDefaults.standard.set(issued, forKey: epochID)
                }
                try? session?.updateApplicationContext(["received": id, "namesOK": true])
                if let session, session.isReachable {
                    session.sendMessage(["received": id, "namesOK": true], replyHandler: { _ in }, errorHandler: { _ in })
                }
                message = hasKey ? "密钥与预设名已保存" : "已清除配对"
            } catch { message = "请解锁后重试同步" }
        }
        private func pull() {
            guard let session, session.activationState == .activated, session.isReachable else { return }
            session.sendMessage(
                ["pull": 1],
                replyHandler: { context in
                    DispatchQueue.main.async { if !context.isEmpty { self.accept(context) } }
                },
                errorHandler: { _ in
                    DispatchQueue.main.async { if !self.hasKey { self.message = "等待 iPhone 发送" } }
                })
        }
        func sessionReachabilityDidChange(_ session: WCSession) {
            DispatchQueue.main.async { self.pull() }
        }
    #endif
    func refresh() {
        reload()
        guard let session, session.activationState == .activated else {
            session?.activate()
            return
        }
        #if os(iOS)
            publish()
        #else
            accept(session.receivedApplicationContext)
            pull()
        #endif
    }
    func session(
        _ session: WCSession, activationDidCompleteWith activationState: WCSessionActivationState, error: Error?
    ) {
        DispatchQueue.main.async {
            if activationState == .activated { self.refresh() } else { self.message = "手表通信未就绪" }
        }
    }
    func session(_ session: WCSession, didReceiveApplicationContext applicationContext: [String: Any]) {
        DispatchQueue.main.async {
            #if os(iOS)
                if applicationContext["received"] as? String == self.revision {
                    self.receipt(applicationContext)
                }
            #else
                self.accept(session.receivedApplicationContext)
            #endif
        }
    }
}

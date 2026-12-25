import SwiftUI

@main
struct SquareLightMobile: App {
    @StateObject private var radio = SquareCentral()
    @StateObject private var store = PairStore()
    @Environment(\.scenePhase) private var scene
    var body: some Scene {
        WindowGroup {
            MobileShell()
                .environmentObject(radio)
                .environmentObject(store)
                .preferredColorScheme(.dark)
                .tint(SL.orange)
                .onChange(of: scene) { _, state in
                    if state == .active { store.refresh() }
                    if state != .active { radio.cancelUnsentAdjustment() }
                }
        }
    }
}

enum SL {
    static let base = Color(white: 20 / 255)
    static let panel = Color(white: 32 / 255)
    static let raised = Color(white: 46 / 255)
    static let muted = Color(white: 0.67)
    static let orange = Color(red: 1, green: 122 / 255, blue: 0)
    static let line = Color.white.opacity(0.095)
    static let green = Color(red: 0.38, green: 0.85, blue: 0.57)
    static let mono = Font.system(size: 13, weight: .semibold, design: .monospaced)
}

struct SquareMark: View {
    var body: some View {
        ZStack {
            RoundedRectangle(cornerRadius: 9, style: .continuous).fill(SL.orange)
            Image(systemName: "bolt.fill").font(.system(size: 20, weight: .bold)).foregroundStyle(.black)
        }.frame(width: 33, height: 33).accessibilityHidden(true)
    }
}
struct Surface: ViewModifier {
    var active: Bool = false
    func body(content: Content) -> some View {
        content.background(
            active ? SL.orange.opacity(0.075) : SL.panel,
            in: RoundedRectangle(cornerRadius: 19, style: .continuous)
        )
        .overlay(
            RoundedRectangle(cornerRadius: 19, style: .continuous)
                .strokeBorder(active ? SL.orange.opacity(0.88) : SL.line, lineWidth: active ? 1.5 : 0.75))
    }
}
extension View {
    func surface(_ active: Bool = false) -> some View { modifier(Surface(active: active)) }
    func captionStyle() -> some View {
        font(.system(size: 12, weight: .medium)).foregroundStyle(SL.muted)
    }
}

struct PadStyle: ButtonStyle {
    var active = false
    var prominent = false
    @Environment(\.isEnabled) private var enabled
    func makeBody(configuration: Configuration) -> some View {
        let hot = prominent || active
        return configuration.label
            .font(.system(size: 15, weight: .semibold))
            .lineLimit(1).minimumScaleFactor(0.78)
            .foregroundStyle(hot ? Color.black : Color.white)
            .frame(maxWidth: .infinity, minHeight: prominent ? 54 : 46)
            .background(hot ? SL.orange : SL.raised, in: RoundedRectangle(cornerRadius: 14, style: .continuous))
            .overlay(RoundedRectangle(cornerRadius: 14).strokeBorder(SL.line))
            .opacity(enabled ? (configuration.isPressed ? 0.68 : 1) : 0.43)
            .scaleEffect(configuration.isPressed ? 0.97 : 1)
            .animation(.easeOut(duration: 0.09), value: configuration.isPressed)
    }
}
struct LinkIndicator: View {
    let phase: SquareCentral.Phase
    let lastRFSeconds: TimeInterval?
    @Environment(\.accessibilityReduceMotion) var noMotion
    @State private var pulse = false
    var body: some View {
        let ready = phase == .ready || phase == .collecting
        let tint = ready ? SL.green : phase == .offline ? SL.muted : SL.orange
        HStack(spacing: 7) {
            Circle().fill(tint).frame(width: 7, height: 7)
                .shadow(color: tint.opacity(ready ? 0.35 : 0), radius: 4)
            Text(phase.title).font(.system(size: 12, weight: .medium))
            if ready, let seconds = lastRFSeconds {
                Text(String(format: "上次 %.2f 秒", seconds))
                    .font(.system(size: 11, weight: .medium).monospacedDigit())
                    .foregroundStyle(SL.muted).lineLimit(1).minimumScaleFactor(0.8)
            }
        }.foregroundStyle(tint)
            .opacity(phase == .syncingRF && pulse && !noMotion ? 0.4 : 1)
            .onChange(of: phase, initial: true) { _, p in
                if p == .syncingRF {
                    withAnimation(.easeInOut(duration: 0.72).repeatForever(autoreverses: true)) { pulse = true }
                } else {
                    pulse = false
                }
            }
    }
}

struct MobileShell: View {
    @EnvironmentObject private var radio: SquareCentral
    @EnvironmentObject private var store: PairStore
    private enum Page { case controls, presets, setup }
    @State private var page = Page.controls
    @State private var address = false
    @State private var confirmHSS = false
    @State private var wired = false
    var body: some View {
        VStack(spacing: 0) {
            HStack(spacing: 11) {
                SquareMark()
                VStack(alignment: .leading, spacing: 3) {
                    Text("Square Light").font(.system(size: 21, weight: .bold, design: .rounded))
                    LinkIndicator(phase: radio.phase, lastRFSeconds: radio.lastRFSeconds)
                }
                Spacer()
                Button {
                    if radio.phase != .offline {
                        radio.release()
                    } else if store.hasKey {
                        radio.connect()
                    } else {
                        page = .setup
                    }
                } label: {
                    Label(
                        radio.phase == .offline
                            ? (store.hasKey ? "连接" : "配对")
                            : (radio.phase == .pairing || radio.phase == .scanning ? "取消" : "释放给手表"),
                        systemImage: radio.phase == .offline ? "link" : "applewatch"
                    )
                    .font(.system(size: 14, weight: .medium))
                    .foregroundStyle(SL.orange).lineLimit(1).minimumScaleFactor(0.72)
                    .padding(.horizontal, 11).frame(height: 38)
                    .background(SL.orange.opacity(0.12), in: Capsule()).frame(minHeight: 44)
                }.disabled(!radio.mayRelease).accessibilityIdentifier("connection")
            }.padding(.horizontal, 19).padding(.vertical, 9)

            if let s = radio.display {
                HStack(spacing: 0) {
                    Button {
                        if s.solo != 0 || s.hss == 1 { radio.notice = "退出 SOLO 并关闭 HSS 后即可修改频道与 ID" }
                        else { address = true }
                    } label: {
                        HStack(spacing: 2) {
                            field("CH", String(format: "%02d", s.ch))
                            field("ID", s.idText)
                            Image(systemName: "chevron.down").font(.system(size: 9, weight: .bold))
                        }.padding(.horizontal, 5).frame(minHeight: 44).contentShape(Rectangle())
                    }.buttonStyle(.plain).disabled(!radio.ready).accessibilityIdentifier("address")
                    rule
                    Menu {
                        ForEach(["1.0", "0.3", "0.1"], id: \.self) { t in
                            Button("\(t) EV") { radio.command("step \(t)") }
                        }
                    } label: {
                        HStack(spacing: 4) {
                            Image(systemName: "dial.low").font(.system(size: 13))
                            Text(s.stepText + " EV").font(SL.mono)
                            Image(systemName: "chevron.down").font(.system(size: 8, weight: .bold))
                        }.frame(maxWidth: .infinity, minHeight: 44)
                    }.foregroundStyle(.white).disabled(!radio.ready).accessibilityLabel("步进 \(s.stepText) EV")
                    rule
                    Button { confirmHSS = true } label: {
                        Text("HSS").font(SL.mono)
                        .foregroundStyle(s.hss == 1 ? SL.orange : SL.muted)
                        .padding(.horizontal, 7).padding(.vertical, 3)
                        .background(
                            (s.hss == 1 ? SL.orange : .white).opacity(0.09),
                            in: RoundedRectangle(cornerRadius: 5)
                        )
                        .frame(maxWidth: .infinity)
                    }.buttonStyle(.plain).disabled(!radio.ready || s.solo != 0)
                        .accessibilityLabel(s.hss == 1 ? "HSS 已开启" : "HSS 已关闭")
                }.padding(.horizontal, 5).background(SL.panel, in: RoundedRectangle(cornerRadius: 14))
                    .padding(.horizontal, 16).padding(.bottom, 6)
            }
            if let m = radio.notice {
                Button {
                    radio.notice = nil
                } label: {
                    HStack {
                        Image(systemName: "exclamationmark.circle")
                        Text(m).multilineTextAlignment(.leading)
                        Spacer()
                        Image(systemName: "xmark").font(.caption)
                    }.font(.subheadline).foregroundStyle(SL.orange).padding(12)
                        .background(SL.orange.opacity(0.10), in: RoundedRectangle(cornerRadius: 12))
                }.padding(.horizontal, 16).padding(.vertical, 5)
            }
            if page == .setup {
                SettingsPage()
            } else if page == .presets {
                PresetPage()
            } else if radio.display != nil {
                ControlPage()
            } else {
                WelcomePage { page = .setup }
            }
            HStack(spacing: 8) {
                tab("控光", "slider.horizontal.3", .controls)
                tab("场景预设", "square.grid.2x2", .presets)
                tab("配置", "gearshape", .setup)
            }.disabled(radio.phase == .collecting || radio.phase == .sending || radio.phase == .syncingRF).padding(.top, 7).padding(.bottom, 3).padding(.horizontal, 16)
                .background(SL.base).overlay(alignment: .top) { Rectangle().fill(SL.line).frame(height: 0.7) }
        }
        .background(SL.base.ignoresSafeArea())
        .sheet(isPresented: $address) {
            if let s = radio.snapshot { AddressSheet(ch: s.ch, id: s.id) }
        }
        .alert("切换高速同步？", isPresented: $confirmHSS) {
            Button("取消", role: .cancel) {}
            Button("确认") {
                if let s = radio.snapshot, s.solo == 0 { radio.command(s.hss == 1 ? "hss off" : "hss on") }
            }
        } message: { Text("会重发各组设置。X 模板在 HSS 下最低为 1/16。") }
        .onAppear {
            guard !wired else { return }
            wired = true
            let store = self.store
            radio.hasCredential = { [weak store] in store?.key }
            radio.saveCredential = { [weak store] key in
                guard let store else { throw SquareError.key }
                try store.replace(key)
            }
            let selection = $page
            radio.didPair = { selection.wrappedValue = .controls }
            #if DEBUG && targetEnvironment(simulator)
                if ProcessInfo.processInfo.arguments.contains("-PanelFixture") {
                    radio.loadFixture()
                }
                if CommandLine.arguments.contains("-Named") { store.loadExampleNames() }
                if ProcessInfo.processInfo.arguments.contains("-PresetsFixture") { page = .presets }
                if ProcessInfo.processInfo.arguments.contains("-SetupFixture") { page = .setup }
            #endif
        }
    }
    private var rule: some View { Rectangle().fill(SL.line).frame(width: 1, height: 15) }
    private func field(_ title: String, _ value: String) -> some View {
        HStack(spacing: 5) {
            Text(title).font(.system(size: 11, weight: .medium)).foregroundStyle(SL.muted)
            Text(value).font(SL.mono)
        }.frame(maxWidth: .infinity)
    }
    private func tab(_ title: String, _ image: String, _ value: Page) -> some View {
        Button {
            page = value
        } label: {
            HStack(spacing: 5) {
                Image(systemName: image).font(.system(size: 16, weight: .medium))
                Text(title).font(.system(size: 14, weight: .semibold))
            }.foregroundStyle(page == value ? SL.orange : SL.muted)
                .frame(maxWidth: .infinity, minHeight: 47).contentShape(Rectangle())
        }.accessibilityAddTraits(page == value ? .isSelected : [])
    }
}

struct WelcomePage: View {
    @EnvironmentObject private var store: PairStore
    @EnvironmentObject private var radio: SquareCentral
    var setup: () -> Void
    var body: some View {
        ScrollView {
            VStack(spacing: 18) {
                BoardArt().frame(width: 216, height: 198).padding(.top, 44)
                VStack(spacing: 8) {
                    Text(store.hasKey ? "连接 SuperMini" : "从一块 SuperMini 开始")
                        .font(.title2.bold())
                    Text(store.hasKey ? "给板子供电，连接后读取灯组状态。" : "接通电源，长按 BOOT 约 2 秒。\n指示灯快闪时松手，即可配对。")
                        .font(.subheadline).foregroundStyle(SL.muted).multilineTextAlignment(.center)
                        .lineSpacing(4)
                }
                Button {
                    if store.hasKey { radio.connect() } else { radio.connect(pairing: true) }
                } label: {
                    Label(store.hasKey ? "连接控光板" : "配对设备", systemImage: "link")
                }
                .buttonStyle(PadStyle(prominent: true)).disabled(radio.phase != .offline)
                .padding(.top, 10)
                Button("查看配对与配置", action: setup).font(.subheadline).frame(minHeight: 44)
            }.padding(.horizontal, 28)
        }.frame(maxWidth: .infinity, maxHeight: .infinity)
    }
}

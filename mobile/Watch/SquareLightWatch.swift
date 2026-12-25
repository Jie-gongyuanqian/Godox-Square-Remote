// SPDX-License-Identifier: GPL-3.0-or-later
import SwiftUI

@main
struct SquareLightWatch: App {
    @StateObject private var store = PairStore()
    @StateObject private var radio = SquareCentral()
    var body: some Scene {
        WindowGroup {
            WatchFace()
                .environmentObject(store)
                .environmentObject(radio)
                .tint(Wrist.orange)
        }
    }
}

enum Wrist {
    static let orange = Color(red: 1, green: 122 / 255, blue: 0)
    static let grey = Color(white: 0.65)
    static let panel = Color(white: 0.13)
    static let green = Color(red: 0.31, green: 0.88, blue: 0.62)
    static func number(_ size: CGFloat, _ weight: Font.Weight = .semibold) -> Font {
        .system(size: size, weight: weight, design: .rounded).monospacedDigit()
    }
}

import WatchKit

struct WatchFace: View {
    @EnvironmentObject private var radio: SquareCentral
    @EnvironmentObject private var store: PairStore
    @Environment(\.scenePhase) private var scene
    @State private var page = 0
    @State private var wired = false
    @State private var standby = false
    @State private var retiring = false
    @State private var fixture = false
    @State private var confirm: Int?

    private func start() {
        guard wired, scene == .active, store.hasKey, !fixture, !standby, !retiring,
              radio.phase == .offline, radio.notice == nil else { return }
        radio.connect()
    }
    private func release() {
        radio.cancelUnsentAdjustment()
        confirm = nil
        retiring = true
        finishRelease()
    }
    private func finishRelease() {
        guard retiring && radio.mayRelease else { return }
        if radio.phase != .offline { radio.release() }
        radio.forgetDisplay()
        retiring = false
        page = 0
    }
    private func prepare() {
        guard !wired else { return }
        wired = true
        let source = store
        radio.hasCredential = { [weak source] in source?.key }
        #if DEBUG && targetEnvironment(simulator)
            let args = CommandLine.arguments
            if args.contains("-WristFixture") {
                fixture = true
                radio.loadFixture()
                if args.contains("-Named") { store.loadExampleNames() }
                if args.contains("-PowerPage") { page = 1 }
                if args.contains("-ToolsPage") { page = 2 }
                return
            }
        #endif
        start()
    }
    var body: some View {
        ZStack {
            Color(white: 20/255).ignoresSafeArea()
            if !retiring, let s = radio.display, radio.phase != .offline {
                TabView(selection: $page) {
                    PresetsScreen(state: s).tag(0)
                    PowerScreen(state: s).tag(1)
                    tools(s).tag(2)
                }
                .tabViewStyle(.verticalPage)
                .overlay {
                    if s.solo != 0 {
                        RoundedRectangle(cornerRadius: 43, style: .continuous)
                            .strokeBorder(Wrist.orange,lineWidth: 2.0)
                            .ignoresSafeArea().allowsHitTesting(false)
                    }
                }
            } else { disconnected }
        }
        .alert("试闪 \(radio.display?.sel ?? "") 组？", isPresented: Binding(
            get: { confirm != nil }, set: { if !$0 { confirm = nil } }), presenting: confirm
        ) { g in
            Button("取消", role: .cancel) {}
            Button("确认试闪", role: .destructive) {
                guard scene == .active, page == 2, radio.snapshot?.selection == g else { return }
                radio.testConfirmed(group: g)
            }
        } message: { _ in Text("将闪光一次，避开人眼。") }
        .onAppear { prepare() }
        .onChange(of: page) { _, _ in
            confirm = nil
            radio.cancelHeldDrag()
        }
        .onChange(of: scene) { _, p in
            if p == .active {
                if !fixture { store.refresh(); start() }
            } else {
                radio.cancelUnsentAdjustment()
                confirm = nil
                if p == .background { release() }
            }
        }
        .onChange(of: store.credentialRevision) { _, _ in
            if !fixture { release(); radio.notice = nil; start() }
        }
        .onChange(of: radio.phase) { _, p in
            if p == .offline { page = 0; confirm = nil }
            finishRelease()
        }
        .onChange(of: radio.rfConfirmations) { _, _ in
            if !fixture && scene == .active { WKInterfaceDevice.current().play(.success) }
        }
        .onChange(of: radio.notice) { _, msg in
            if !fixture && scene == .active && msg != nil { WKInterfaceDevice.current().play(.failure) }
        }
    }

    private var disconnected: some View {
        let paired = store.hasKey || fixture
        let busy = radio.phase != .offline || retiring
        return VStack(spacing: 8) {
            Label("Square Light", systemImage: "bolt.fill").font(Wrist.number(18,.bold))
                .foregroundStyle(Wrist.orange)
            HStack(spacing: 5) {
                Circle().fill(busy ? Wrist.orange : Wrist.grey).frame(width: 6,height: 6)
                Text(busy ? radio.phase.title : "未连接")
            }.font(.footnote)
            Text(radio.notice ?? (paired ? "请先在 iPhone 释放连接" : "在 iPhone 打开配置，长按板上 BOOT 2 秒完成配对"))
                .font(.caption2).lineLimit(3).minimumScaleFactor(0.7)
                .foregroundStyle(Wrist.grey).multilineTextAlignment(.center)
            Button(busy ? "取消" : paired ? "连接控光板" : "刷新同步") {
                if busy { standby = true; release() }
                else if fixture {
                    #if DEBUG && targetEnvironment(simulator)
                        radio.loadFixture()
                    #endif
                } else if paired { standby = false; radio.connect() }
                else { store.refresh() }
            }.buttonStyle(.borderedProminent).tint(Wrist.orange).foregroundStyle(.black)
                .controlSize(.small).disabled(retiring).accessibilityIdentifier("connect")
        }.padding(.horizontal, 7)
    }
    private func tools(_ s: Snapshot) -> some View {
        VStack(spacing: 6) {
            StatusRow(state: s, title: "\(s.sel) 组 · 工具")
            HStack(spacing: 6) {
                action(s.solo == 0 ? "SOLO" : "退出独亮","scope","solo",on: s.solo != 0) {
                    radio.command(s.solo == 0 ? "solo \(s.sel)" : "solo off")
                }
                action(radio.cooling > 0 ? "\(radio.cooling) 秒" : "试闪 \(s.sel)","bolt.fill","flash",on: false) {
                    confirm = s.selection
                }.disabled(!s.enabled(s.selection) || s.locked(s.selection) || radio.cooling > 0)
            }
            HStack(spacing: 6) {
                action("SYNC","arrow.triangle.2.circlepath","sync",on: false) { radio.command("sync") }
                action("断开连接","power","release",on: false) {
                    standby = true
                    release()
                }
            }
        }.padding(.horizontal, 8).padding(.vertical, 3)
    }
    private func action(_ name: String,_ icon: String,_ id: String,on: Bool, fire: @escaping () -> Void) -> some View {
        Button(action: fire) {
            VStack(spacing: 5) {
                Image(systemName: icon).font(.system(size: 18, weight:.semibold))
                    .foregroundStyle(on ? .black : Wrist.orange)
                Text(name).font(.system(size: 13,weight:.semibold)).minimumScaleFactor(0.75).lineLimit(1)
            }.frame(maxWidth: .infinity,maxHeight: .infinity)
                .foregroundStyle(on ? Color.black : Color.white)
                .background(on ? Wrist.orange : Wrist.panel,in: RoundedRectangle(cornerRadius: 15))
        }.buttonStyle(.plain).disabled(!radio.ready).accessibilityIdentifier(id)
    }
}

struct StatusRow: View {
    @EnvironmentObject private var radio: SquareCentral
    @Environment(\.accessibilityReduceMotion) private var reduce
    let state: Snapshot
    var title: String?
    @State private var pulse = false
    var body: some View {
        let waiting = !radio.canAdjust
        HStack(spacing: 5) {
            Circle().fill(waiting || radio.notice != nil ? Wrist.orange : Wrist.green)
                .frame(width: 7,height: 7).opacity(waiting && pulse && !reduce ? 0.35 : 1)
            Text(radio.notice ?? (waiting ? radio.phase.title : title ?? String(format:"CH%02d · ID%@",state.ch,state.idText)))
                .lineLimit(1).minimumScaleFactor(0.57)
                .foregroundStyle(radio.notice != nil || waiting ? Wrist.orange : Color.white)
        }.font(Wrist.number(12)).frame(height: 17)
            .onChange(of: waiting, initial: true) { _, active in
                if active && !reduce {
                    withAnimation(.easeInOut(duration: 0.65).repeatForever(autoreverses: true)) { pulse = true }
                } else { pulse = false }
            }
            .accessibilityElement(children: .combine).accessibilityIdentifier("status")
    }
}

struct PresetsScreen: View {
    @EnvironmentObject private var radio: SquareCentral
    @EnvironmentObject private var store: PairStore
    let state: Snapshot
    var body: some View {
        VStack(spacing: 6) {
            StatusRow(state: state)
            ForEach(0..<2,id: \.self) { r in
                HStack(spacing: 6) {
                    preset(2*r+1)
                    preset(2*r+2)
                }
            }
        }.padding(.horizontal,8).padding(.vertical,3)
    }
    private func preset(_ k: Int) -> some View {
        let slot = state.p[k-1]
        let same = slot == state.sceneSlot && state.solo == 0
        let groups = Snapshot.groups.enumerated().compactMap { slot[1] & (1 << $0.offset) == 0 ? nil : $0.element }.joined()
        let detail = (store.names.slots[k-1].isEmpty ? "" : "P\(k) · ") + (groups.isEmpty ? "OFF" : groups)
        return Button {
            radio.command("set preset \(k)")
        } label: {
            VStack(spacing: 4) {
                Text(store.names.label(k)).font(Wrist.number(19,.bold))
                    .lineLimit(2).minimumScaleFactor(0.53).multilineTextAlignment(.center)
                Text(detail).font(Wrist.number(11,.medium)).lineLimit(1).minimumScaleFactor(0.7)
                    .foregroundStyle(same ? Color.black.opacity(0.74) : Wrist.grey)
            }
            .padding(.horizontal,4).frame(maxWidth:.infinity,maxHeight:.infinity)
            .foregroundStyle(same ? Color.black : Wrist.orange)
            .background(same ? Wrist.orange : Wrist.panel,in:RoundedRectangle(cornerRadius:16))
        }.buttonStyle(.plain).disabled(!radio.ready).accessibilityIdentifier("preset-\(k)")
    }
}

struct PowerScreen: View {
    @EnvironmentObject private var radio: SquareCentral
    let state: Snapshot
    var body: some View {
        let g = state.selection
        let on = state.enabled(g)
        let pending = radio.phase == .collecting
        return VStack(spacing: 5) {
            HStack(spacing: 4) {
                ForEach(state.channels,id:\.self) { j in
                    let letter = Snapshot.groups[j]
                    Button {
                        if g != j { radio.command("select \(letter)") }
                    } label: {
                        Text(letter).font(Wrist.number(17,.bold))
                            .frame(maxWidth:.infinity,minHeight:32)
                            .background(g == j ? Wrist.orange : Wrist.panel,in:Capsule())
                            .foregroundStyle(g == j ? .black : state.enabled(j) ? .white : Wrist.grey)
                    }.buttonStyle(.plain).disabled(!radio.ready || state.solo != 0)
                        .accessibilityIdentifier("group-"+letter)
                }
            }
            HStack(spacing: 5) {
                Text(Snapshot.power(state.out[g+1])).font(Wrist.number(35,.bold))
                    .lineLimit(1).minimumScaleFactor(0.5).foregroundStyle(pending ? Wrist.orange : on ? Color.white : Wrist.grey)
                    .accessibilityIdentifier("power")
                Spacer(minLength: 0)
                Button { radio.command("mode \(state.sel) \(on ? "OFF" : "M")") } label: {
                    Text(on ? "M" : "OFF").font(Wrist.number(14,.bold))
                        .frame(width:49,height:34).foregroundStyle(on ? Wrist.orange : Wrist.grey)
                        .background(Wrist.panel,in: Capsule())
                }.buttonStyle(.plain).disabled(!radio.ready || state.solo != 0)
                    .accessibilityIdentifier("mode")
            }.padding(.horizontal, 3).frame(maxHeight:.infinity)
            PowerTrack(state: state,reference: g)
            StatusRow(state: state, title: pending ? "停手后提交" : "\(state.kind(g)) · \(state.stepText) EV" + (state.hss == 1 ? " · HSS" : ""))
        }.padding(.horizontal, 8).padding(.vertical,3)
    }
}

import SwiftUI

struct ControlPage: View {
    @EnvironmentObject private var radio: SquareCentral
    @EnvironmentObject private var store: PairStore
    @State private var all = false
    @State private var confirmGroup: Int?

    var body: some View {
        GeometryReader { geometry in
            if let s = radio.display {
                let compact = s.channels.count > 2
                ScrollView {
                    VStack(spacing: 12) {
                        if radio.phase == .offline {
                            Text("上次读取的目标值 · 重新连接后可操作").captionStyle()
                        }
                        ForEach(s.channels, id: \.self) { g in
                            GroupRow(state: s, g: g, compact: compact, all: all && s.solo == 0)
                        }
                        if !compact && !all {
                            HStack(spacing: 5) {
                                Image(systemName: "hand.tap")
                                Text(s.solo == 0 ? "点组名静音 · 点数字选组 · 上滑精调" : "独亮期间只调整所选组")
                            }.captionStyle().frame(minHeight: 18)
                        }
                        Spacer(minLength: 0)
                        HStack(spacing: 10) {
                            Button {
                                all.toggle()
                            } label: {
                                Label("ALL 联调", systemImage: "square.stack.3d.up")
                            }.buttonStyle(PadStyle(active: all && s.solo == 0))
                                .disabled(!radio.ready || s.solo != 0 || s.out[0] == 0)
                            Button {
                                all = false
                                radio.command(s.solo != 0 ? "solo off" : "solo \(s.sel)")
                            } label: {
                                Label(s.solo != 0 ? "退出 SOLO" : "SOLO · \(s.sel)", systemImage: "scope")
                            }.buttonStyle(PadStyle(active: s.solo != 0)).disabled(!radio.ready)
                        }
                        if all && s.solo == 0 {
                            HStack {
                                Button {
                                    radio.adjust(group: nil, direction: -1)
                                } label: {
                                    Label("全部减", systemImage: "minus")
                                }
                                Button {
                                    radio.adjust(group: nil, direction: 1)
                                } label: {
                                    Label("全部加", systemImage: "plus")
                                }
                            }.buttonStyle(PadStyle()).disabled(!radio.canAdjust)
                        }
                        VStack(spacing: 9) {
                            HStack {
                                Text("场景预设").font(.system(size: 14, weight: .semibold))
                                Spacer()
                                Text("轻点调用").captionStyle()
                            }
                            HStack(spacing: 9) {
                                ForEach(1...4, id: \.self) { k in
                                    let slot = s.p[k - 1]
                                    let live = slot == [s.active] + s.out + [s.hss]
                                    PresetKey(title: store.names.label(k), number: k, mask: slot[1], matches: live) {
                                        guard radio.ready else { return }
                                        all = false
                                        radio.command("set preset \(k)")
                                    }
                                    .disabled(!radio.ready).opacity(radio.ready ? 1 : 0.62)
                                }
                            }
                        }.padding(.vertical, 5)
                        HStack(spacing: 10) {
                            Button {
                                radio.command("sync")
                            } label: {
                                Label("SYNC", systemImage: "arrow.triangle.2.circlepath").frame(minHeight: 54)
                            }
                            .buttonStyle(PadStyle()).disabled(!radio.ready)
                            Button {
                                confirmGroup = s.selection
                            } label: {
                                Label(
                                    radio.cooling > 0 ? "\(radio.cooling) 秒" : "试闪 \(s.sel)",
                                    systemImage: "bolt.fill")
                            }.buttonStyle(PadStyle(prominent: true))
                                .disabled(!radio.ready || !s.enabled(s.selection) || radio.cooling > 0)
                        }
                    }.padding(.horizontal, 16).padding(.vertical, 10)
                        .frame(minHeight: geometry.size.height)
                }
                .onChange(of: radio.phase) { _, phase in
                    if phase == .offline { all = false }
                }
                .alert(
                    "试闪 \(s.sel) 组？",
                    isPresented: Binding(
                        get: { confirmGroup != nil },
                        set: { if !$0 { confirmGroup = nil } }), presenting: confirmGroup
                ) { group in
                    Button("取消", role: .cancel) {}
                    Button("确认试闪", role: .destructive) {
                        if radio.snapshot?.selection == group { radio.testConfirmed(group: group) }
                    }
                } message: { _ in
                    Text("将触发一次闪光。请先确认频道、ID 和灯组，避免直视灯头。")
                }
            }
        }
    }
}

struct GroupRow: View {
    @EnvironmentObject private var radio: SquareCentral
    let state: Snapshot
    @State private var fine = false
    let g: Int
    let compact: Bool
    let all: Bool
    var body: some View {
        let letter = Snapshot.groups[g]
        let on = state.enabled(g)
        let active = all ? on : state.selection == g
        let lock = state.locked(g)
        let raw = state.out[g + 1]
        let value = Snapshot.power(raw).components(separatedBy: "+")
        let waiting = radio.phase == .collecting && radio.snapshot?.out[g+1] != raw
        VStack(spacing: 9) {
        HStack(spacing: 12) {

            Button {
                radio.command("mode \(letter) \(on ? "OFF" : "M")")
            } label: {
                VStack(spacing: 3) {
                    Text(letter).font(.system(size: 26, weight: .bold, design: .rounded))
                    Text(on ? "M" : "OFF").font(.system(size: 11, weight: .bold, design: .monospaced))
                }.frame(width: 50, height: compact ? 57 : 68)
                    .foregroundStyle(active ? Color.black : on ? .white : SL.muted)
                    .background(active ? SL.orange : SL.raised, in: RoundedRectangle(cornerRadius: 13))
            }
            .buttonStyle(.plain)
            .accessibilityLabel("\(letter) 组，\(on ? "静音":"恢复 M 档")")
            .disabled(!radio.ready || state.solo != 0 || lock)
            Button {
                if radio.ready { radio.command("select \(letter)") }
            } label: {
                VStack(alignment: .leading, spacing: compact ? 4 : 8) {
                    HStack(spacing: 6) {
                        Text("\(state.kind(g))").font(SL.mono).foregroundStyle(active ? SL.orange : SL.muted)
                        if !compact && state.solo == 0 && state.roles[g] == 0 {
                            Text("最低 " + Snapshot.power(state.cap(g))).captionStyle().minimumScaleFactor(0.75)
                                .lineLimit(1)
                        }
                        if state.roles[g] != 0 { Text("R\(state.roles[g])").captionStyle() }
                        if state.solo == 1 << g { Text("SOLO").font(SL.mono).foregroundStyle(SL.orange) }
                        if lock { Image(systemName: "lock.fill").font(.caption) }
                    }
                    HStack(alignment: .firstTextBaseline, spacing: 3) {
                        Text(value[0]).font(
                            .system(size: compact ? 30 : 39, weight: .semibold, design: .rounded)
                        ).monospacedDigit()
                        if value.count == 2 {
                            Text("+" + value[1]).font(.system(size: 17, weight: .medium, design: .rounded))
                        }
                    }.lineLimit(1).minimumScaleFactor(0.52).foregroundStyle(waiting ? SL.orange : on ? Color.white : SL.muted)
                }.frame(maxWidth: .infinity, alignment: .leading).contentShape(Rectangle())
            }.buttonStyle(.plain).disabled((!radio.ready && !waiting) || lock || all)
                .simultaneousGesture(DragGesture(minimumDistance: 14).onEnded { v in
                    if v.translation.height < -22, -v.translation.height > abs(v.translation.width),
                        radio.ready, !all, on, !lock { fine = true }
                })
                .accessibilityIdentifier("power-" + letter)
                .accessibilityValue(Snapshot.power(raw))
                .accessibilityAction(named: "精调") { if on && !lock && !all { fine = true } }
                .accessibilityLabel("选中 \(letter) 组，功率 \(Snapshot.power(raw))")
            if waiting {
                Text("待发送").font(.caption.bold()).foregroundStyle(SL.orange)
            } else if on && !lock && !all {
                Image(systemName: "chevron.up.2").font(.footnote).foregroundStyle(SL.muted)
            }
        }
        PowerTrack(state: state, reference: g, all: all)
        }.padding(.horizontal, 13).padding(.vertical, compact ? 9 : 12)
            .surface(active).opacity(lock ? 0.36 : 1)
            .sheet(isPresented: $fine) {
                PowerSheet(state: state, group: g, initial: raw, action: "应用") { target in
                    radio.applyTargets([g: target], baseline: state)
                }
            }
            #if DEBUG && targetEnvironment(simulator)
            .onAppear { if g == 0 && CommandLine.arguments.contains("-PowerFixture") { fine = true } }
            #endif
    }
}

struct PresetKey: View {
    let title: String
    let number: Int, mask: Int, matches: Bool
    var action: () -> Void
    @Environment(\.isEnabled) var enabled
    var body: some View {
        VStack(spacing: 6) {
            Text(title).font(.system(size: 16, weight: .semibold, design: .rounded))
                .lineLimit(1).minimumScaleFactor(0.57)
            HStack(spacing: 4) {
                ForEach(0..<4, id: \.self) { g in
                    Capsule().fill(mask & (1 << g) == 0 ? SL.raised : SL.orange)
                        .frame(width: 7, height: 3)
                }
            }
        }.frame(maxWidth: .infinity, minHeight: 55)
            .background(SL.panel, in: RoundedRectangle(cornerRadius: 12))
            .overlay(RoundedRectangle(cornerRadius: 12).strokeBorder(matches ? SL.orange : SL.line))
            .contentShape(Rectangle())
            .onTapGesture { if enabled { action() } }
            .accessibilityElement(children: .ignore)
            .accessibilityLabel(title)
            .accessibilityValue(matches ? "当前场景" : "")
            .accessibilityAddTraits(.isButton)
            .accessibilityIdentifier("recall-\(number)")
            .accessibilityAction { if enabled { action() } }
    }
}

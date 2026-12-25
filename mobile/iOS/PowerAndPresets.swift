// SPDX-License-Identifier: GPL-3.0-or-later
import SwiftUI

struct PowerSheet: View {
    @Environment(\.dismiss) private var dismiss
    @EnvironmentObject private var radio: SquareCentral
    let state: Snapshot
    let group: Int
    let initial: Int
    let action: String
    let commit: (Int) -> Void
    @State private var selected: Int
    init(state: Snapshot, group: Int, initial: Int, action: String, commit: @escaping (Int) -> Void) {
        self.state = state
        self.group = group
        self.initial = initial
        self.action = action
        self.commit = commit
        _selected = State(initialValue: initial)
    }

    var body: some View {
        let values = state.legalPowers(group)
        NavigationStack {
            VStack(spacing: 12) {
                Text(Snapshot.power(selected))
                    .font(.system(size: 44, weight: .bold, design: .rounded)).monospacedDigit()
                    .foregroundStyle(SL.orange).contentTransition(.numericText())
                Text("当前 \(Snapshot.power(initial))  ·  \(state.kind(group)) 模板  ·  最低 \(Snapshot.power(state.cap(group)))")
                    .font(.footnote).foregroundStyle(SL.muted)
                Picker("目标功率", selection: $selected) {
                    ForEach(values, id: \.self) { raw in
                        Text(Snapshot.power(raw)).monospacedDigit().tag(raw)
                    }
                }.pickerStyle(.wheel).frame(maxHeight: 168).clipped().accessibilityIdentifier("power-wheel")
                LazyVGrid(columns: Array(repeating: GridItem(.flexible(), spacing: 6), count: 4), spacing: 6) {
                    ForEach(values.filter { $0 % 10 == 0 }, id: \.self) { raw in
                        Button(Snapshot.power(raw)) { selected = raw }
                            .buttonStyle(PadStyle(active: selected == raw))
                            .accessibilityIdentifier("stop-\(raw)")
                    }
                }
                Button("\(action) · \(Snapshot.power(selected))") {
                    guard radio.ready, values.contains(selected) else { return }
                    dismiss()
                    if initial != selected { commit(selected) }
                }.buttonStyle(PadStyle(prominent: true))
                    .disabled(!radio.ready || initial == selected)
                    .accessibilityIdentifier("commit-power")
            }
            .padding(.horizontal, 18)
            .navigationTitle("\(Snapshot.groups[group]) 组精调").navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .cancellationAction) { Button("取消") { dismiss() } }
            }
        }
        .presentationDetents([.height(570), .large]).presentationDragIndicator(.visible)
        .onChange(of: radio.phase) { _, phase in if phase == .offline { dismiss() } }
    }
}

struct PresetPage: View {
    @EnvironmentObject private var radio: SquareCentral
    @State private var slot = 1
    @EnvironmentObject private var store: PairStore
    @State private var customName = ""
    @FocusState private var typing: Bool
    @State private var nameAtSave = ""
    @State private var draft: [Int: Int] = [:]
    @State private var editGroup: Int?
    @State private var confirm = false
    @State private var saving: Int?
    @State private var checking: [Int: Int] = [:]
    @State private var result: String?
    @State private var confirmRecall = false

    var body: some View {
        if let s = radio.snapshot, radio.phase != .offline {
            ScrollView {
                VStack(alignment: .leading, spacing: 15) {
                    Text("场景预设").font(.title2.bold())
                    HStack(spacing: 8) {
                        ForEach(1...4, id: \.self) { k in
                            Button("P\(k)") { slot = k; result = nil; customName = store.names.slots[k-1]; typing = false }
                                .buttonStyle(PadStyle(active: k == slot)).disabled(!radio.ready)
                                .accessibilityIdentifier("slot-\(k)")
                        }
                    }
                    HStack(spacing: 10) {
                        Image(systemName:"pencil").foregroundStyle(SL.orange)
                        TextField("预设名，留空显示 P\(slot)", text: $customName)
                            .focused($typing).submitLabel(.done)
                            .onSubmit { store.rename(slot, to: customName); typing = false }
                            .onChange(of: customName) { _, v in
                                if v.count > 12 { customName = String(v.prefix(12)) }
                            }.accessibilityIdentifier("scene-name")
                        Button("保存名称") {
                            store.rename(slot, to: customName)
                            customName = store.names.slots[slot-1]
                            typing = false
                            result = "名称已保存，手表同步进度见配置"
                        }.disabled(!radio.ready || customName == store.names.slots[slot-1])
                            .font(.subheadline.bold()).accessibilityIdentifier("save-name")
                    }.padding(.horizontal,14).frame(minHeight:50).surface()
                    slotSummary(s)
                    HStack {
                        Text("编辑当前场景").font(.headline)
                        Spacer()
                        if !draft.isEmpty {
                            Button("撤销修改") { draft.removeAll() }.font(.footnote)
                        } else {
                            Text(s.hss == 1 ? "HSS" : "普通同步").captionStyle()
                        }
                    }
                    ForEach(s.channels, id: \.self) { g in
                        draftRow(s, g)
                    }
                    if s.solo != 0 {
                        Button("退出 SOLO 后编辑") { radio.command("solo off") }
                            .buttonStyle(PadStyle()).disabled(!radio.ready)
                    } else {
                        Text("点功率精调，选好后统一应用。M/OFF 立即生效。保存会写入板端，覆盖所选预设。")
                            .font(.footnote).foregroundStyle(SL.muted)
                        if let result {
                            Text(result).font(.subheadline.weight(.medium)).foregroundStyle(SL.green)
                        }
                        if draft.isEmpty {
                            Button("保存当前场景到 P\(slot)") { confirm = true }
                                .buttonStyle(PadStyle(prominent: true))
                                .disabled(!radio.ready || saving != nil || !checking.isEmpty)
                                .accessibilityIdentifier("save-scene")
                        } else {
                            Button("应用 \(draft.count) 组调功") {
                                result = nil
                                checking = draft
                                draft.removeAll()
                                radio.applyTargets(checking, baseline: s)
                                if radio.ready { checking.removeAll() }
                            }.buttonStyle(PadStyle(prominent: true)).disabled(!radio.ready)
                                .accessibilityIdentifier("apply-scene")
                        }
                    }
                }.padding(16)
            }
            .scrollDismissesKeyboard(.interactively)
            .onAppear { customName = store.names.slots[slot-1] }
            .sheet(isPresented: Binding(get: { editGroup != nil }, set: { if !$0 { editGroup = nil } })) {
                if let g = editGroup {
                    PowerSheet(state: s, group: g, initial: draft[g] ?? s.out[g+1], action: "选定") { v in
                        result = nil
                        draft[g] = v == s.out[g+1] ? nil : v
                    }
                }
            }
            .alert("覆盖 P\(slot)？", isPresented: $confirm) {
                Button("取消", role: .cancel) {}
                Button("保存", role: .destructive) {
                    guard radio.ready, draft.isEmpty, s.solo == 0 else { return }
                    result = nil
                    nameAtSave = customName
                    saving = slot
                    radio.command("config save \(slot)")
                    if radio.ready { saving = nil }
                }
            } message: { Text("保存当前灯组、功率、静音和 HSS，不触发试闪。") }
            .alert("调用 P\(slot) 到现场？", isPresented: $confirmRecall) {
                Button("取消", role: .cancel) {}
                Button("调用") { result = nil; radio.command("set preset \(slot)") }
            } message: { Text("灯组会切换为这套预设，随后可继续编辑。") }
            .onChange(of: radio.phase) { _, p in
                guard p == .ready, let verified = radio.snapshot else { return }
                if let k = saving {
                    saving = nil
                    if radio.notice == nil && verified.p[k-1] == verified.sceneSlot {
                        store.rename(k, to: nameAtSave)
                        result = "P\(k) 已保存 · 板端已核对"
                    } else if radio.notice == nil { radio.notice = "保存未确认，请检查预设" }
                }
                if !checking.isEmpty {
                    if radio.notice == nil && checking.allSatisfy({ verified.out[$0.key+1] == $0.value }) {
                        result = "已应用，可保存至 P\(slot)"
                    } else if radio.notice == nil { radio.notice = SquareWire.unknown }
                    checking.removeAll()
                }
            }
            .onDisappear { checking = [:]; saving = nil; draft = [:] }
        } else {
            ContentUnavailableView("连接后编辑预设", systemImage: "square.grid.2x2",
                                   description: Text("P1–P4 保存在 SuperMini 上。"))
        }
    }

    private func slotSummary(_ s: Snapshot) -> some View {
        let p = s.p[slot-1]
        return VStack(alignment: .leading, spacing: 8) {
            HStack {
                Text("P\(slot) 已存场景").font(.headline)
                if p[6] == 1 { Text("HSS").font(.caption.bold()).foregroundStyle(SL.orange) }
                Spacer()
                Button("调用后编辑") { confirmRecall = true }.font(.subheadline.weight(.medium))
                    .disabled(!radio.ready || !draft.isEmpty)
            }
            HStack(spacing: 0) {
                ForEach(0..<4, id: \.self) { g in
                    let visible = p[0] & (1 << g) != 0
                    let enabled = p[1] & (1 << g) != 0
                    VStack(spacing: 4) {
                        Text(Snapshot.groups[g]).font(SL.mono).foregroundStyle(visible ? SL.orange : SL.muted)
                        Text(visible ? (enabled ? Snapshot.power(p[g+2]) : "OFF") : "—")
                            .font(.system(size: 14, weight: .semibold, design: .rounded))
                            .monospacedDigit().lineLimit(1).minimumScaleFactor(0.6)
                    }.frame(maxWidth: .infinity)
                }
            }
        }.padding(15).surface()
    }
    private func draftRow(_ s: Snapshot, _ g: Int) -> some View {
        let letter = Snapshot.groups[g]
        return HStack(spacing: 10) {
            Button("\(letter)  \(s.enabled(g) ? "M" : "OFF")") {
                result = nil
                radio.command("mode \(letter) \(s.enabled(g) ? "OFF" : "M")")
            }.buttonStyle(PadStyle(active: s.enabled(g))).frame(width: 73)
                .disabled(!draft.isEmpty)
            Button { editGroup = g } label: {
                HStack {
                    Text(Snapshot.power(draft[g] ?? s.out[g+1]))
                        .font(.system(size: 25, weight: .bold, design: .rounded)).monospacedDigit()
                        .foregroundStyle(draft[g] == nil ? Color.white : SL.orange)
                    Spacer()
                    Text(s.kind(g)).font(SL.mono).foregroundStyle(SL.muted)
                    Image(systemName: "chevron.up.chevron.down").foregroundStyle(SL.orange)
                }.contentShape(Rectangle()).frame(minHeight: 48)
            }.buttonStyle(.plain).disabled(!s.enabled(g)).accessibilityIdentifier("edit-" + letter)
        }.padding(11).surface().disabled(!radio.ready || s.solo != 0)
    }
}

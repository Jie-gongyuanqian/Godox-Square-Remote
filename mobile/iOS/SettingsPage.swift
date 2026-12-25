import SwiftUI

struct BoardArt: View {
    var body: some View {
        Canvas { ctx, size in
            let scale = min(size.width / 196, size.height / 182)
            ctx.translateBy(x: size.width / 2, y: size.height / 2)
            ctx.scaleBy(x: scale, y: scale)
            ctx.rotate(by: .degrees(-9))
            func rect(_ x: Double, _ y: Double, _ w: Double, _ h: Double, _ r: Double, _ color: Color) {
                ctx.fill(
                    Path(roundedRect: CGRect(x: x, y: y, width: w, height: h), cornerRadius: r),
                    with: .color(color))
            }
            rect(-54, -72, 108, 151, 9, Color(white: 0.07))
            rect(-54, -76, 108, 150, 9, Color(white: 0.37))
            rect(-53, -75, 106, 148, 8, Color(white: 0.17))
            for k in 0..<9 {
                let y = Double(k) * 16 - 68
                for x in [-48.0, 40.0] {
                    rect(x, y, 8, 8, 4, Color(red: 0.74, green: 0.59, blue: 0.35))
                    rect(x + 1.7, y + 1.7, 4.6, 4.6, 2.3, SL.base)
                }
            }
            rect(-18, -83, 36, 26, 4, Color(white: 0.64))
            rect(-14, -81, 28, 6, 3, Color(white: 0.13))
            rect(-28, -23, 56, 56, 6, Color(white: 0.09))
            ctx.draw(
                Text("S3").font(.system(size: 19, weight: .bold, design: .rounded)).foregroundStyle(.gray),
                at: CGPoint(x: 0, y: 5))
            for i in 0..<5 { rect(-28 + Double(i) * 12, 45, 7, 14, 2, Color(white: 0.35)) }
            for x in [-34.0, 18.0] {
                rect(x, -51, 16, 14, 3, Color(white: 0.48))
                rect(x + 3, -49, 10, 10, 5, x < 0 ? SL.orange : .black)
            }
            rect(-4, -48, 8, 8, 2, SL.orange)
            ctx.stroke(
                Path(ellipseIn: CGRect(x: -42, y: -60, width: 32, height: 32)), with: .color(SL.orange),
                lineWidth: 1.6)
            ctx.stroke(
                Path(ellipseIn: CGRect(x: -48, y: -66, width: 44, height: 44)),
                with: .color(SL.orange.opacity(0.34)), lineWidth: 1)
        }.accessibilityHidden(true)
    }
}
struct SettingsPage: View {
    @EnvironmentObject private var radio: SquareCentral
    @EnvironmentObject private var store: PairStore
    @State private var manual = ""
    @State private var advanced = false
    @State private var forget = false
    @State private var confirmRemove: Int?
    @State private var address = false
    @State private var confirmHSS = false
    var body: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 18) {
                VStack(alignment: .leading, spacing: 14) {
                    HStack(spacing: 6) {
                        VStack(alignment: .leading, spacing: 8) {
                            Text("SuperMini").font(.title2.bold())
                            Text("通电后长按 BOOT 约 2 秒，\n指示灯快闪时松开。\n请在 30 秒内完成配对。")
                                .font(.system(size: 14)).lineSpacing(4).foregroundStyle(SL.muted).fixedSize(
                                    horizontal: false, vertical: true)
                        }
                        Spacer(minLength: 0)
                        BoardArt().frame(width: 100, height: 109)
                    }
                    if radio.phase == .offline {
                        Button {
                            radio.connect(pairing: true)
                        } label: {
                            Label(store.hasKey ? "重新配对" : "配对设备", systemImage: "link.badge.plus")
                        }.buttonStyle(PadStyle(prominent: true))
                    } else if radio.phase == .pairing {
                        Button {
                            radio.release()
                        } label: {
                            HStack {
                                ProgressView()
                                Text("等待配对 · 取消")
                            }
                        }
                        .buttonStyle(PadStyle())
                    } else {
                        Button {
                            radio.release()
                        } label: {
                            Label("断开连接以便换端", systemImage: "power")
                        }
                        .buttonStyle(PadStyle()).disabled(!radio.mayRelease)
                    }
                    if store.hasKey {
                        HStack {
                            Label("密钥已存入钥匙串", systemImage: "lock.fill").captionStyle()
                            Spacer()
                            Button("忘记设备", role: .destructive) { forget = true }
                                .font(.subheadline).disabled(!radio.mayRelease)
                        }
                    }
                    Divider()
                    HStack(spacing: 10) {
                        Image(systemName: "applewatch").font(.title2)
                        VStack(alignment: .leading, spacing: 4) {
                            Text("手表 · 密钥与预设名").font(.subheadline.weight(.semibold))
                            Text(store.message).captionStyle()
                        }
                        Spacer()
                        Button {
                            store.repush()
                        } label: {
                            Label("重推", systemImage: "arrow.triangle.2.circlepath").font(.footnote.weight(.semibold)).frame(minHeight: 44)
                        }.accessibilityLabel("重新同步密钥和预设名")
                    }
                }.padding(16).surface()

                if let s = radio.display {
                    VStack(alignment: .leading, spacing: 14) {
                        Text("无线设置").font(.headline)
                        Button {
                            address = true
                        } label: {
                            HStack {
                                Text("频道与 ID")
                                Spacer()
                                Text("CH \(String(format:"%02d",s.ch))   ID \(s.idText)").font(SL.mono)
                                Image(systemName: "chevron.right").font(.caption)
                            }.frame(minHeight: 36)
                        }.disabled(!radio.ready || s.solo != 0 || s.hss != 0)
                        if s.solo != 0 || s.hss != 0 { Text("退出 SOLO 并关闭 HSS 后可修改地址").captionStyle() }
                        Divider()
                        HStack {
                            Text("步进")
                            Picker(
                                "步进",
                                selection: Binding(get: { s.stepText }, set: { radio.command("step \($0)") })
                            ) {
                                ForEach(["1.0", "0.3", "0.1"], id: \.self) { Text($0).tag($0) }
                            }.pickerStyle(.segmented).disabled(!radio.ready).frame(maxWidth: 230)
                        }
                        Divider()
                        Toggle("高速同步 HSS", isOn: Binding(get: { s.hss == 1 }, set: { _ in confirmHSS = true }))
                            .disabled(!radio.ready || s.solo != 0)
                        Text("开启后，X 模板最低功率为 1/16。关闭时恢复开启前功率。").captionStyle()
                    }.padding(16).surface()
                    VStack(alignment: .leading, spacing: 14) {
                        Text("灯组管理").font(.headline)
                        Text("L  1/128     S  1/256     X  1/1024").font(SL.mono).foregroundStyle(SL.muted)
                        ForEach(0..<4, id: \.self) { g in
                            Divider()
                            groupRow(s, g)
                        }
                        Text("新增组默认静音。切换模板前请核对已保存的预设。").captionStyle()
                    }.padding(16).surface().disabled(!radio.ready || s.solo != 0)
                } else {
                    Label("连接后可修改频道、灯组、步进与 HSS", systemImage: "slider.horizontal.3")
                        .font(.footnote).foregroundStyle(SL.muted).padding(.horizontal, 5)
                }
                DisclosureGroup("高级 · 手动导入", isExpanded: $advanced) {
                    VStack(alignment: .leading, spacing: 12) {
                        Text("仅在已有此板密钥时使用。导入后先验证板端签名，再保存。").captionStyle()
                        SecureField("64 位十六进制密钥", text: $manual).textInputAutocapitalization(.never)
                            .autocorrectionDisabled().font(.body.monospaced())
                            .padding(12).background(SL.base, in: RoundedRectangle(cornerRadius: 10))
                        Button("验证并导入") {
                            defer { manual = "" }
                            guard let bytes = Data(hex: manual.trimmingCharacters(in: .whitespacesAndNewlines)),
                                bytes.count == 32
                            else {
                                radio.notice = "请输入 64 位十六进制密钥"
                                return
                            }
                            radio.connect(manual: bytes)
                        }.buttonStyle(PadStyle()).disabled(radio.phase != .offline)
                    }.padding(.top, 12)
                }.padding(16).surface()
                Text("普通重配会保留旧设备的权限。如需撤销旧权限，通电运行后长按 BOOT 超过 8 秒，待闪烁加快再松开并重新配对。")
                    .captionStyle().padding(.horizontal, 5)
            }.padding(16)
        }
        .scrollDismissesKeyboard(.interactively)
        .sheet(isPresented: $address) {
            if let s = radio.snapshot { AddressSheet(ch: s.ch, id: s.id).environmentObject(radio) }
        }
        .alert("忘记这块控光板？", isPresented: $forget) {
            Button("忘记", role: .destructive) {
                do {
                    radio.release()
                    try store.replace(nil)
                    UserDefaults.standard.removeObject(forKey: "square.lastPeer")
                    radio.forgetDisplay()
                } catch { radio.notice = error.localizedDescription }
            }
            Button("取消", role: .cancel) {}
        } message: {
            Text("清除本机密钥并通知手表。其他已领取密钥的设备仍可连接。")
        }
        .alert(
            "移除灯组？",
            isPresented: Binding(get: { confirmRemove != nil }, set: { if !$0 { confirmRemove = nil } }),
            presenting: confirmRemove
        ) { g in
            Button("移除 \(Snapshot.groups[g])", role: .destructive) {
                radio.command("group \(Snapshot.groups[g]) remove")
            }
            Button("取消", role: .cancel) {}
        } message: { _ in
            Text("将向这个组发出 OFF 指令。")
        }
        .alert("切换高速同步？", isPresented: $confirmHSS) {
            Button("确认") { if let s = radio.snapshot { radio.command(s.hss == 1 ? "hss off" : "hss on") } }
            Button("取消", role: .cancel) {}
        } message: {
            Text("将重新发送所有可见灯组的设置。X 模板在 HSS 下最低为 1/16。")
        }
        .onDisappear { manual = "" }
    }
    @ViewBuilder private func groupRow(_ s: Snapshot, _ g: Int) -> some View {
        let name = Snapshot.groups[g]
        HStack(spacing: 8) {
            Text(name).font(.title3.bold()).frame(width: 30)
            if s.channels.contains(g) {
                Menu {
                    ForEach(["L", "S", "X"], id: \.self) { t in
                        Button(t) { radio.command("group \(name) type \(t)") }
                    }
                } label: {
                    Label(s.kind(g), systemImage: "chevron.up.chevron.down").frame(minWidth: 60, minHeight: 44)
                }
                .disabled(s.hss == 1)
                Spacer()
                Menu {
                    ForEach(0...4, id: \.self) { r in
                        Button("角色 \(r)") { radio.command("group \(name) role \(r)") }
                    }
                } label: {
                    Text("角色 \(s.roles[g]) ⌄").frame(minHeight: 44)
                }
                Spacer()
                Button(role: .destructive) {
                    confirmRemove = g
                } label: {
                    Image(systemName: "minus.circle").frame(width: 44, height: 44)
                }.disabled(s.channels.count == 1).accessibilityLabel("移除 \(name)")
            } else {
                Text("未添加").captionStyle()
                Spacer()
                Menu {
                    ForEach(["L", "S", "X"], id: \.self) { t in
                        Button("模板 \(t)") { radio.command("group \(name) add \(t)") }
                    }
                } label: {
                    Label("添加", systemImage: "plus").frame(minHeight: 44)
                }.disabled(s.hss == 1)
            }
        }.font(.subheadline)
    }
}
struct AddressSheet: View {
    @EnvironmentObject var radio: SquareCentral
    @Environment(\.dismiss) var dismiss
    @State var ch: Int
    @State var id: Int
    var body: some View {
        NavigationStack {
            VStack {
                HStack {
                    Picker("频道", selection: $ch) {
                        ForEach(1...32, id: \.self) { Text(String(format: "CH %02d", $0)).tag($0) }
                    }
                    Picker("ID", selection: $id) {
                        ForEach(0...99, id: \.self) {
                            Text($0 == 0 ? "ID OFF" : String(format: "ID %02d", $0)).tag($0)
                        }
                    }
                }.pickerStyle(.wheel)
                Text("请把灯设为相同频道和 ID。保存后不会自动发射。").captionStyle()
            }.navigationTitle("频道与 ID").navigationBarTitleDisplayMode(.inline)
                .toolbar {
                    ToolbarItem(placement: .cancellationAction) { Button("取消") { dismiss() } }
                    ToolbarItem(placement: .confirmationAction) {
                        Button("保存") {
                            radio.command("addr \(ch) \(id)")
                            dismiss()
                        }
                        .disabled(!radio.ready || radio.snapshot?.hss != 0 || radio.snapshot?.solo != 0)
                    }
                }
        }.presentationDetents([.medium, .large])
    }
}

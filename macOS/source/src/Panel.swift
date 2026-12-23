import SwiftUI

private let ink = Color(red: 0.052, green: 0.054, blue: 0.066)
private let tile = Color(red: 0.116, green: 0.12, blue: 0.145)
private let orange = Color(red: 1, green: 0.52, blue: 0.085)
private let dim = Color(red: 0.65, green: 0.67, blue: 0.72)
private let dot = Color(red: 0.52, green: 0.91, blue: 0.59)
private func round(_ n: CGFloat = 10) -> RoundedRectangle {
  RoundedRectangle(cornerRadius: n, style: .continuous)
}
private struct Push: ButtonStyle {
  func makeBody(configuration: Configuration) -> some View {
    configuration.label.opacity(configuration.isPressed ? 0.6 : 1).scaleEffect(
      configuration.isPressed ? 0.97 : 1)
  }
}
private struct Key: View {
  var text: String
  var icon: String
  var active: Bool
  var action: () -> Void
  init(_ t: String = "", icon: String = "", lit: Bool = false, _ action: @escaping () -> Void) {
    text = t
    self.icon = icon
    active = lit
    self.action = action
  }
  var body: some View {
    Button(action: action) {
      HStack(spacing: 4) {
        if !icon.isEmpty { Image(systemName: icon) }
        if !text.isEmpty { Text(text) }
      }.font(.system(size: 12, weight: .semibold)).lineLimit(1).minimumScaleFactor(0.75)
        .frame(maxWidth: .infinity, maxHeight: .infinity)
        .foregroundStyle(active ? ink : .white)
        .background(active ? orange : Color.white.opacity(0.087), in: round(9))
        .contentShape(Rectangle())
    }.buttonStyle(Push())
  }
}
private struct Card: View {
  @EnvironmentObject var m: Controls
  let g: Int
  private var hovered: Bool { m.hovered == g }
  var body: some View {
    let name = names[g]
    let c = m.state?.cfg
    let exists = c?.has(g) == true
    let on = m.state?.on(g) == true
    let sel = g == m.selected || (m.linked && on)
    let blocked = (m.state?.solo ?? 0) != 0
    let p = m.state?.output[g + 1] ?? 60
    let role = roles[c?.roles[g] ?? 0]
    let limit =
      c?.type(g) == "X" ? (c?.hss_enabled == true ? 40 : 100) : (c?.type(g) == "L" ? 70 : 80)
    let maxText = limit == 40 ? "HSS 下限" : "下限"
    let value = power(p).split(separator: "+")
    HStack(spacing: 10) {
      VStack(spacing: 4) {
        Text(name).font(.system(size: 24, weight: .bold, design: .rounded))
        Text(
          role == "未标注"
            ? (c == nil ? "组别" : c?.type(g) == "X" ? "超低" : c?.type(g) == "S" ? "主流" : "标准") : role
        ).font(.system(size: 10, weight: .medium))
      }.frame(width: 47, height: 56).foregroundStyle(sel && exists ? ink : on ? .white : dim)
        .background(sel && exists ? orange : Color.white.opacity(0.055), in: round())
      VStack(alignment: .leading, spacing: 3) {
        HStack(alignment: .lastTextBaseline, spacing: 3) {
          Text(exists ? String(value[0]) : "—").font(
            .system(size: 26, weight: .semibold, design: .rounded)
          ).monospacedDigit()
          if exists && value.count > 1 {
            Text("+" + value[1]).font(.system(size: 13, weight: .bold)).foregroundStyle(
              on ? orange : dim)
          }
        }.lineLimit(1).minimumScaleFactor(0.7)
        Text(
          !exists
            ? (c == nil ? "未连接" : "未启用")
            : blocked && !on && (c!.live[0] & (1 << g)) != 0
              ? "临时静音" : "\(maxText)  1/\(String(1<<(limit/10)))"
        )
        .font(.system(size: 10, weight: .medium)).foregroundStyle(
          limit == 40 && p == 40 && on ? orange : dim)
      }.frame(maxWidth: .infinity, alignment: .leading).foregroundStyle(on ? .white : dim)
      if exists {
        Button {
          m.choose(g)
          m.send("mode \(name) " + (on ? "OFF" : "M"))
        } label: {
          Text(on ? "M" : "OFF").font(.system(size: 12, weight: .bold))
            .frame(width: 42, height: 33).foregroundStyle(on ? orange : dim)
            .background((on ? orange : dim).opacity(0.12), in: round(9))
        }.buttonStyle(Push()).disabled(!m.usable || blocked).accessibilityLabel(
          name + (on ? " 关闭" : " 开启"))
        HStack(spacing: 5) {
          Key(icon: "minus") { m.adjust(g, false) }.accessibilityLabel(name + " 减光")
          Key(icon: "plus") { m.adjust(g, true) }.accessibilityLabel(name + " 加光")
        }.frame(width: 81, height: 36).disabled(!m.usable || !on).opacity(on ? 1 : 0.3)
      } else if c != nil {
        Key("添加组", icon: "plus") { m.send("group \(name) add \(c!.type(g))") }
          .frame(width: 90, height: 34).disabled(!m.usable || blocked)
      }
    }.padding(.horizontal, 10).frame(height: 76)
      .background(sel && exists ? orange.opacity(0.085) : tile, in: round(15))
      .overlay(
        round(15).stroke(
          sel && exists ? orange.opacity(0.8) : .white.opacity(hovered ? 0.27 : 0.035), lineWidth: 1
        )
      )
      .contentShape(Rectangle()).onTapGesture { m.choose(g) }.onHover {
        if $0 { m.hovered = g } else if hovered { m.hovered = nil }
      }
      .onGeometryChange(for: CGRect.self) {
        $0.frame(in: .named("root"))
      } action: {
        m.cardRects[g] = $0
      }
      .contextMenu {
        if let cfg = c {
          ForEach(0..<5) { r in
            Button((cfg.roles[g] == r ? "✓  " : "") + roles[r]) {
              m.send("group \(name) role \(r)")
            }
          }
          Divider()
          ForEach(["L", "S", "X"], id: \.self) { k in
            Button(
              (cfg.type(g) == k ? "✓  " : "") + "下限  "
                + (k == "L" ? "1/128" : k == "S" ? "1/256" : "1/1024")
            ) {
              m.send("group \(name) type \(k)")
            }
          }
          if exists && cfg.active.nonzeroBitCount > 1 {
            Divider()
            Button("关闭并移除 " + name) { m.send("group \(name) remove") }
          }
        }
      }
  }
}
private struct Presets: View {
  @EnvironmentObject var m: Controls
  var body: some View {
    VStack(spacing: 10) {
      HStack {
        Text("布光预设").bold()
        Spacer()
        Text("点按调用 · 长按或右键保存").font(.caption).foregroundStyle(dim)
      }
      if let c = m.state?.cfg {
        LazyVGrid(columns: [GridItem(.flexible()), GridItem(.flexible())], spacing: 10) {
          ForEach(0..<4) { i in
            let slot = c.presets[i]
            let save = { m.send("config save \(i+1)") }
            let load = { m.send("set preset \(i+1)") }
            VStack(spacing: 7) {
              HStack {
                Text("P\(i+1)").font(.system(size: 20, weight: .bold)).foregroundStyle(orange)
                Spacer()
                if (c.preset_hss & (1 << i)) != 0 { Text("HSS").font(.caption.bold()) }
              }
              ForEach(0..<4) { g in
                HStack {
                  Text(names[g]).foregroundStyle(dim)
                  Spacer()
                  Text(
                    (c.preset_active[i] & (1 << g)) == 0
                      ? "—" : (slot[0] & (1 << g)) == 0 ? "OFF" : power(slot[g + 1]))
                }.font(.system(size: 12, weight: .medium)).monospacedDigit()
              }
            }.padding(13).frame(maxWidth: .infinity).background(tile, in: round(13)).contentShape(
              Rectangle()
            )
            .gesture(
              LongPressGesture(minimumDuration: 0.7).exclusively(before: TapGesture()).onEnded {
                result in
                switch result {
                case .first: save()
                case .second: load()
                }
              }
            )
            .contextMenu { Button("保存当前布光至 P\(i+1)", action: save) }
            .accessibilityElement(children: .combine).accessibilityAction { load() }
          }
        }
      }
    }.frame(height: 328)
  }
}
private struct Address: View {
  @EnvironmentObject var m: Controls
  func adjuster(_ title: String, value: Binding<Int>, range: ClosedRange<Int>) -> some View {
    HStack {
      Text(title).font(.headline).frame(width: 50)
      Key(icon: "minus") { value.wrappedValue = max(range.lowerBound, value.wrappedValue - 1) }
      Menu(value.wrappedValue == 0 ? "OFF" : String(format: "%02d", value.wrappedValue)) {
        ForEach(range, id: \.self) { i in
          Button(i == 0 ? "OFF" : String(format: "%02d", i)) { value.wrappedValue = i }
        }
      }.frame(width: 86)
      Key(icon: "plus") { value.wrappedValue = min(range.upperBound, value.wrappedValue + 1) }
    }.frame(height: 39)
  }
  var body: some View {
    VStack(spacing: 19) {
      Text("无线地址").font(.title3.bold())
      adjuster("CH", value: $m.ch, range: 1...32)
      adjuster("ID", value: $m.id, range: 0...99)
      Text("只改方屏地址。请在灯具上设置相同的频道和 ID，\n确认后再用 SYNC 重发参数。").font(.caption).foregroundStyle(dim)
        .multilineTextAlignment(.center)
      HStack {
        Key("取消") { m.address = false }
        Key("保存地址", lit: true) { m.send("state", change: [m.ch, m.id]) }
      }.frame(height: 36)
    }.padding(16).frame(height: 328).background(tile, in: round(14))
  }
}
struct PanelView: View {
  @EnvironmentObject var m: Controls
  var body: some View {
    let s = m.state
    let c = s?.cfg
    let solo = (s?.solo ?? 0) != 0
    VStack(spacing: 11) {
      HStack(spacing: 7) {
        Image(systemName: "bolt.fill").font(.system(size: 16)).foregroundStyle(orange)
        Text("Square Light").font(.system(size: 15, weight: .bold, design: .rounded))
        Spacer()
        Circle().fill(s == nil ? Color.red : dot).frame(width: 7, height: 7)
        Text("USB").font(.system(size: 10, weight: .bold)).foregroundStyle(dim)
        Button {
          m.hotkeys?(!m.shortcuts)
        } label: {
          Image(systemName: "keyboard").foregroundStyle(m.shortcuts ? orange : dim).frame(
            width: 26, height: 24)
        }
        .help("切换全局快捷键  ⌃⌥ ↑↓ 调功 · ←→ 切组 · 空格试闪")
        Button {
          m.hide?()
        } label: {
          Image(systemName: "xmark").foregroundStyle(dim).frame(width: 19, height: 24)
        }.help("隐藏面板")
      }.buttonStyle(.plain).frame(height: 24)
      HStack(spacing: 6) {
        Key(c?.address ?? "CH —   ID —", lit: m.address) {
          if let c {
            m.ch = c.ch
            m.id = c.id
            m.address.toggle()
            m.presets = false
          }
        }.frame(width: 139).disabled(solo || c?.hss_enabled == true).help("调整频道与 ID，先退出 SOLO 与 HSS")
        Key((c?.step ?? "—") + " EV", icon: "dial.low") {
          m.send("step " + (c?.step == "1.0" ? "0.3" : c?.step == "0.3" ? "0.1" : "1.0"))
        }
        Key("HSS", lit: c?.hss_enabled == true) {
          m.send(c?.hss_enabled == true ? "hss off" : "hss on")
        }
        .frame(width: 67).disabled(solo || m.address).help("开启后 iT32 最低 1/16，退出时恢复原功率")
      }.frame(height: 34).disabled(!m.usable)
      if m.address {
        Address()
      } else if m.presets {
        Presets()
      } else {
        VStack(spacing: 8) { ForEach(0..<4) { Card(g: $0) } }
      }
      HStack(spacing: 5) {
        Key("ALL", lit: m.linked) { m.linked.toggle() }.disabled(solo || m.presets)
        Key("SOLO", lit: solo) {
          m.linked = false
          m.send(solo ? "solo off" : "solo " + names[m.selected])
        }.disabled(m.presets)
        Key("预设", lit: m.presets) { m.presets.toggle() }
        Key("SYNC") { m.send("sync") }.disabled(m.presets)
        Key("试 " + names[m.selected], icon: "bolt.fill", lit: true) { m.flash() }
          .frame(width: 73).disabled(s?.on(m.selected) != true || m.presets).opacity(
            s?.on(m.selected) == true && !m.presets ? 1 : 0.4
          )
          .help("仅试闪当前组，间隔至少 4 秒")
      }.frame(height: 41).disabled(!m.usable || m.address).opacity(s == nil || m.address ? 0.42 : 1)
      HStack(spacing: 6) {
        Image(systemName: m.waiting ? "antenna.radiowaves.left.and.right" : "info.circle")
        Text(
          s == nil || s?.locked == 1
            ? m.status
            : m.waiting
              ? "正在发送…"
              : !m.notice.isEmpty
                ? m.notice
                : m.linked ? "全部开启组联调 · 滚轮调功" : solo ? "仅 " + names[m.selected] + " 组独亮" : m.hint)
        Spacer(minLength: 1)
        Text("V24").font(.system(size: 10, weight: .bold, design: .rounded))
      }.frame(height: 15).font(.system(size: 11)).foregroundStyle(dim).lineLimit(1)
        .minimumScaleFactor(0.8)
    }.padding(14).frame(width: 356, height: 514).coordinateSpace(name: "root")
      .background(ink, in: round(19)).overlay(round(19).stroke(.white.opacity(0.14)))
      .foregroundStyle(.white).preferredColorScheme(.dark)
  }
}

// SPDX-License-Identifier: GPL-3.0-or-later
import SwiftUI
#if os(watchOS)
import WatchKit
#endif

struct PowerTrack: View {
    @EnvironmentObject private var radio: SquareCentral
    let state: Snapshot
    let reference: Int
    var all = false
    @State private var dragging = false
    @State private var vertical = false
    @State private var hitLimit = false
    @GestureState private var touching = false
    private var group: Int? { all ? nil : reference }
    private var orange: Color { Color(red: 1, green: 122 / 255, blue: 0) }
    private var enabled: Bool {
        radio.canEdit(group) && state.enabled(reference) && !state.locked(reference)
    }
    private var power: Int { state.out[reference + 1] }
    private var fraction: Double { min(1, max(0,1 - Double(power) / Double(state.cap(reference)))) }
    private func haptic(_ edge: Bool) {
        #if os(watchOS)
            WKInterfaceDevice.current().play(edge ? .retry : .click)
        #endif
    }
    private func nudge(_ direction: Int) {
        guard enabled else { return }
        let ok = radio.adjust(group: group, direction: direction)
        let new = radio.display?.out[reference+1]
        haptic(!ok || new == 0 || new == state.cap(reference))
    }
    private func edge(_ n: Int) -> some View {
        Button { nudge(n) } label: {
            Image(systemName: n < 0 ? "minus" : "plus")
                .font(.system(size: 15,weight:.bold))
                .frame(width: 38,height: 44).contentShape(Rectangle())
                .foregroundStyle(n < 0 && fraction > 0 || n > 0 && fraction == 1 ? Color.black : Color.white)
        }.buttonStyle(.plain).accessibilityIdentifier((n < 0 ? "minus-" : "plus-") + Snapshot.groups[reference])
        .accessibilityLabel(n < 0 ? "减小功率" : "增大功率")
    }
    var body: some View {
        GeometryReader { geo in
            ZStack {
                Capsule().fill(Color(white: 0.23))
                GeometryReader { bounds in
                    let w = bounds.size.width
                    let span = max(1,w - 44)
                    let edge = 22 + span * fraction
                    let filled = fraction == 1 ? w : min(w - 30, max(32, edge + 2))
                    if fraction > 0 {
                        Capsule().fill(orange).frame(width: filled, height: 44)
                    }
                    if edge > 33 && edge < w - 33 {
                        Capsule().fill(Color.white.opacity(0.96))
                            .frame(width: 4, height: 20)
                            .offset(x: edge - 2, y: 12)
                    }
                }.clipShape(Capsule())
                HStack(spacing: 0) {
                    edge(-1)
                    Spacer(minLength: 1)
                    edge(1)
                }
            }
            .contentShape(Capsule())
            .simultaneousGesture(
                DragGesture(minimumDistance: 5, coordinateSpace: .local)
                    .updating($touching) { _, down, _ in down = true }
                    .onChanged { v in
                        guard enabled, !vertical else { return }
                        if !dragging && abs(v.translation.height) > abs(v.translation.width) {
                            vertical = true
                            return
                        }
                        dragging = true
                        let pos = (v.location.x - 22) / max(1, geo.size.width - 44)
                        let old = radio.display?.out[reference + 1]
                        radio.drag(group: group, reference: reference, fraction: pos)
                        let now = radio.display?.out[reference + 1]
                        let edge = now == 0 || now == state.cap(reference)
                        if now != old || (edge && !hitLimit) { haptic(edge) }
                        hitLimit = edge
                    }
                    .onEnded { _ in
                        if dragging { radio.finishDrag() }
                        dragging = false
                        vertical = false
                        hitLimit = false
                    })
            .onChange(of: touching) { _, down in
                if !down && (dragging || vertical) {
                    DispatchQueue.main.async {
                        if dragging && !touching { radio.cancelUnsentAdjustment(); dragging = false }
                        if !touching { vertical = false; hitLimit = false }
                    }
                }
            }
            .accessibilityElement(children: .contain)
            .accessibilityIdentifier("track-" + Snapshot.groups[reference])
        }
        .frame(height: 44)
        .disabled(!enabled).allowsHitTesting(enabled)
        .opacity(enabled || radio.phase == .syncingRF ? 1 : 0.48)
        .onDisappear { if dragging { radio.cancelUnsentAdjustment() } }
    }
}

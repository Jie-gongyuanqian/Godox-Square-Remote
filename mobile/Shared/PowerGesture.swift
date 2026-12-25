// SPDX-License-Identifier: GPL-3.0-or-later
import Foundation

struct PowerGesture {
    static let delay: TimeInterval = 0.4
    let origin: Snapshot
    let group: Int?
    private(set) var preview: Snapshot
    private(set) var linkedSteps = 0
    private(set) var deadline: TimeInterval?
    private(set) var holding = false
    init(_ state: Snapshot, _ group: Int?) {
        self.origin = state
        self.preview = state
        self.group = group
    }

    var commands: [String] {
        guard origin.out != preview.out else { return [] }
        if let group {
            return ["set \(Snapshot.groups[group]) - \(Snapshot.power(preview.out[group + 1]))"]
        }
        return Array(repeating: linkedSteps > 0 ? "set link +" : "set link -", count: abs(linkedSteps))
    }
    mutating func end(at time: TimeInterval) {
        holding = false
        deadline = time + Self.delay
    }
    func ready(at time: TimeInterval) -> Bool {
        guard !holding, let deadline else { return false }
        return time >= deadline
    }
    // ALL steps are always reconstructed from the original verified scene.
    // That keeps a +/− reversal lossless even when one lamp was already at its cap.
    mutating func nudge(_ direction: Int, at time: TimeInterval) throws {
        guard abs(direction) == 1 else { throw SquareError.command }
        if group != nil {
            preview = try preview.adjusted(group, direction: direction)
        } else {
            let count = linkedSteps + direction
            guard abs(count) <= 8 else { throw SquareError.limit("LIMIT") }
            var next = origin
            for _ in 0..<abs(count) { next = try next.adjusted(nil, direction: count.signum()) }
            preview = next
            linkedSteps = count
        }
        end(at: time)
    }
    // Map the track to the nearest reachable stop. The board's power encoding
    // counts tenths *below* full power, so moving right decreases the raw value.
    mutating func drag(_ fraction: Double, reference: Int) throws {
        guard fraction.isFinite, origin.channels.contains(reference), origin.enabled(reference),
              !origin.locked(reference), group == nil || group == reference else { throw SquareError.command }
        let target = Double(origin.cap(reference)) * (1 - min(1, max(0, fraction)))
        let initial = origin.out[reference + 1]
        let direction = target < Double(initial) ? 1 : -1
        var best = origin
        var count = 0
        var distance = abs(Double(initial) - target)
        while count < (group == nil ? 8 : 100) {
            guard let next = try? best.adjusted(group, direction: direction) else { break }
            let d = abs(Double(next.out[reference + 1]) - target)
            guard d < distance else { break }
            best = next
            distance = d
            count += 1
        }
        preview = best
        linkedSteps = group == nil ? count * direction : 0
        holding = true
        deadline = nil
    }
}

struct PresetNames: Codable, Equatable {
    private(set) var slots: [String]
    init(_ values: [String] = []) {
        slots = (0..<4).map { i in
            let raw = i < values.count ? values[i] : ""
            return String(raw.split(whereSeparator: { $0.isWhitespace }).joined(separator: " ").prefix(12))
        }
    }
    func label(_ k: Int) -> String {
        guard (1...4).contains(k), !slots[k-1].isEmpty else { return "P\(k)" }
        return slots[k-1]
    }
    func renamed(_ k: Int, _ title: String) -> PresetNames {
        guard (1...4).contains(k) else { return self }
        var all = slots
        all[k-1] = title
        return PresetNames(all)
    }
    var payload: [String: Any] { ["names": slots] }
    init?(context: [String: Any]) {
        guard let value = context["names"] else { self.init(); return }
        guard let items = value as? [String], items.count == 4 else { return nil }
        self.init(items)
    }
    init(from decoder: Decoder) throws {
        let raw = try decoder.singleValueContainer().decode([String].self)
        guard raw.count == 4 else { throw SquareError.packet }
        self.init(raw)
    }
    func encode(to encoder: Encoder) throws {
        var c = encoder.singleValueContainer()
        try c.encode(slots)
    }
}

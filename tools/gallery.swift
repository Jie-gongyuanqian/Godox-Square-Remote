// Run from the repository root: swift tools/gallery.swift
// Compose the existing UI exports without redrawing any controls.
import AppKit

let panel = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: 1632, pixelsHigh: 728,
  bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false,
  colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
let context = NSGraphicsContext(bitmapImageRep: panel)!
NSGraphicsContext.current = context
context.imageInterpolation = .high
NSColor(white: 0.061, alpha: 1).setFill()
NSRect(x: 0, y: 0, width: 1632, height: 728).fill()

func label(_ text: String, _ x: Int, _ y: Int, _ size: CGFloat, _ color: NSColor) {
    (text as NSString).draw(at: NSPoint(x: x, y: y), withAttributes: [
        .font: NSFont.systemFont(ofSize: size, weight: .semibold), .foregroundColor: color])
}
let warm = NSColor(red: 1, green: 0.54, blue: 0.1, alpha: 1)
let panels = [("field", "分组调光", "ESP32   /   主屏"),
              ("field-presets", "布光预设", "ESP32   /   P1 – P4"),
              ("SquareLight", "Square Light", "macOS   /   悬浮窗")]
for (i, entry) in panels.enumerated() {
    let x = 32 + i * 528
    let image = NSImage(contentsOfFile: "preview/" + entry.0 + ".png")!
    let scale = min(480 / image.size.width, 570 / image.size.height)
    let w = image.size.width * scale, h = image.size.height * scale
    label("0" + String(i + 1), x + 6, 646, 26, warm)
    label(entry.1, x + 62, 641, 32, .white)
    label(entry.2, x + 62, 609, 18, .lightGray)
    NSColor(white: 0.04, alpha: 1).setFill()
    NSBezierPath(roundedRect: NSRect(x: x, y: 18, width: 512, height: 578),
                 xRadius: 25, yRadius: 25).fill()
    image.draw(in: NSRect(x: CGFloat(x) + 256 - w / 2, y: 307 - h / 2, width: w, height: h))
}
context.flushGraphics()
try panel.representation(using: .png, properties: [:])!.write(
    to: URL(fileURLWithPath: "preview/interfaces.png"))

import AppKit

let fm = FileManager.default
let path = "build/SquareLight.iconset"
try fm.createDirectory(atPath: path, withIntermediateDirectories: true)
let hot = NSColor(srgbRed: 1, green: 0.52, blue: 0.085, alpha: 1)
for side in [16, 32, 128, 256, 512] {
  for multiplier in 1...2 {
    let n = side * multiplier
    let rep = NSBitmapImageRep(
      bitmapDataPlanes: nil, pixelsWide: n, pixelsHigh: n, bitsPerSample: 8, samplesPerPixel: 4,
      hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
    NSGraphicsContext.saveGraphicsState()
    let ctx = NSGraphicsContext(bitmapImageRep: rep)!
    NSGraphicsContext.current = ctx
    ctx.cgContext.scaleBy(x: CGFloat(n) / 1024, y: CGFloat(n) / 1024)
    let base = NSBezierPath(
      roundedRect: NSRect(x: 86, y: 86, width: 852, height: 852), xRadius: 202, yRadius: 202)
    NSGradient(starting: NSColor(white: 0.075, alpha: 1), ending: NSColor(white: 0.2, alpha: 1))!
      .draw(in: base, angle: 90)
    NSColor(white: 0.35, alpha: 0.7).setStroke()
    base.lineWidth = 6
    base.stroke()
    for i in 0...2 {
      let x = CGFloat(291 + 221 * i)
      let y = CGFloat([470, 665, 380][i])
      let p = NSBezierPath(
        roundedRect: NSRect(x: x - 19, y: 255, width: 38, height: 514), xRadius: 19, yRadius: 19)
      NSColor(white: 0.33, alpha: 1).setFill()
      p.fill()
      hot.setFill()
      NSBezierPath(
        roundedRect: NSRect(x: x - 19, y: 255, width: 38, height: y - 255), xRadius: 19, yRadius: 19
      ).fill()
      NSColor(white: 0.11, alpha: 1).setFill()
      NSBezierPath(ovalIn: NSRect(x: x - 93, y: y - 93, width: 186, height: 186)).fill()
      (i == 1 ? hot : NSColor.white).setFill()
      NSBezierPath(ovalIn: NSRect(x: x - 69, y: y - 69, width: 138, height: 138)).fill()
    }
    NSGraphicsContext.restoreGraphicsState()
    let name = "icon_\(side)x\(side)" + (multiplier == 2 ? "@2x" : "") + ".png"
    try rep.representation(using: .png, properties: [:])!.write(
      to: URL(fileURLWithPath: path + "/" + name))
  }
}

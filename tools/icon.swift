// The icon, drawn: swift tools/icon.swift art/bloodsekai.ico
import AppKit
func png(_ n: Int) -> Data {
    let r = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: n, pixelsHigh: n, bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB, bytesPerRow: 0, bitsPerPixel: 0)!
    NSGraphicsContext.saveGraphicsState(); NSGraphicsContext.current = NSGraphicsContext(bitmapImageRep: r); let c = NSGraphicsContext.current!.cgContext; c.scaleBy(x: CGFloat(n) / 1024, y: -CGFloat(n) / 1024); c.translateBy(x: 0, y: -1024)
    func box(_ x: CGFloat, _ y: CGFloat, _ w: CGFloat, _ h: CGFloat, _ k: CGFloat) -> NSBezierPath { NSBezierPath(roundedRect: NSRect(x: x, y: y, width: w, height: h), xRadius: k, yRadius: k) }
    let red = NSColor(red: 1, green: 0.32, blue: 0.39, alpha: 1), dark = NSColor(red: 0.09, green: 0.095, blue: 0.12, alpha: 1)
    NSGradient(starting: NSColor(red: 0.21, green: 0.22, blue: 0.28, alpha: 1), ending: dark)!.draw(in: box(32, 32, 960, 960, 216), angle: 90)
    let far = box(420, 232, 400, 270, 48); far.lineWidth = 48; NSColor(white: 0.66, alpha: 1).setStroke(); far.stroke()
    dark.setFill(); box(150, 350, 580, 412, 92).fill(); red.setFill(); box(190, 390, 500, 332, 60).fill(); box(330, 770, 220, 46, 23).fill()
    let p = NSBezierPath(); p.move(to: NSPoint(x: 372, y: 446)); for (x, y) in [(372, 646), (424, 600), (462, 678), (502, 658), (464, 582), (532, 574)] { p.line(to: NSPoint(x: x, y: y)) }; p.close(); p.lineJoinStyle = .round; NSColor.white.setFill(); p.fill()
    NSGraphicsContext.restoreGraphicsState(); return r.representation(using: .png, properties: [:])!
}
func le(_ v: Int, _ n: Int) -> Data { Data((0..<n).map { UInt8(v >> (8 * $0) & 255) }) }
let sizes = [16, 20, 24, 32, 40, 48, 64, 128, 256], all = sizes.map(png); var out = le(0, 2) + le(1, 2) + le(sizes.count, 2), at = 6 + 16 * sizes.count
for (n, d) in zip(sizes, all) { out += le(n & 255, 1) + le(n & 255, 1) + le(0, 2) + le(1, 2) + le(32, 2) + le(d.count, 4) + le(at, 4); at += d.count }
for d in all { out += d }
try! out.write(to: URL(fileURLWithPath: CommandLine.arguments[1])); if CommandLine.arguments.count > 2 { try! all.last!.write(to: URL(fileURLWithPath: CommandLine.arguments[2])) }

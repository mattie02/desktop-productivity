import AppKit
import Foundation

let output = CommandLine.arguments[1]
try FileManager.default.createDirectory(atPath: output, withIntermediateDirectories: true)
for size in [16, 32, 128, 256, 512] {
    for scale in [1, 2] {
        let pixels = size * scale
        let image = NSImage(size: NSSize(width: pixels, height: pixels))
        image.lockFocus()
        let p = CGFloat(pixels)
        let inset = p * 0.07
        let rect = NSRect(x: inset, y: inset, width: p - inset * 2, height: p - inset * 2)
        let path = NSBezierPath(roundedRect: rect, xRadius: p * 0.2, yRadius: p * 0.2)
        let gradient = NSGradient(starting: NSColor(srgbRed: 0.95, green: 0.89, blue: 0.76, alpha: 1),
                                  ending: NSColor(srgbRed: 0.76, green: 0.71, blue: 0.60, alpha: 1))!
        gradient.draw(in: path, angle: -60)
        let ink = NSColor(srgbRed: 0.075, green: 0.09, blue: 0.085, alpha: 1)
        let cream = NSColor(srgbRed: 0.94, green: 0.88, blue: 0.75, alpha: 1)
        ink.setFill()
        NSBezierPath(roundedRect: NSRect(x: p * 0.16, y: p * 0.24, width: p * 0.68, height: p * 0.52), xRadius: p * 0.035, yRadius: p * 0.035).fill()
        NSColor(srgbRed: 0.91, green: 0.69, blue: 0.22, alpha: 1).setFill()
        NSBezierPath(rect: NSRect(x: p * 0.20, y: p * 0.63, width: p * 0.60, height: p * 0.055)).fill()
        cream.setStroke()
        for centerX in [0.34, 0.66] {
            let ring = NSBezierPath(ovalIn: NSRect(x: p * (centerX - 0.10), y: p * 0.37, width: p * 0.20, height: p * 0.20))
            ring.lineWidth = max(1, p * 0.015)
            ring.stroke()
            cream.setFill()
            NSBezierPath(ovalIn: NSRect(x: p * (centerX - 0.025), y: p * 0.445, width: p * 0.05, height: p * 0.05)).fill()
        }
        let line = NSBezierPath()
        line.move(to: NSPoint(x: p * 0.34, y: p * 0.30))
        line.line(to: NSPoint(x: p * 0.66, y: p * 0.30))
        line.lineWidth = max(1, p * 0.015)
        line.stroke()
        image.unlockFocus()
        let bitmap = NSBitmapImageRep(data: image.tiffRepresentation!)!
        let data = bitmap.representation(using: .png, properties: [:])!
        let name = "icon_\(size)x\(size)\(scale == 2 ? "@2x" : "").png"
        try data.write(to: URL(fileURLWithPath: output).appendingPathComponent(name))
    }
}

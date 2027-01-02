// The pieces the window is made of: colours, icons, buttons, fields, and a small layout that only needs a width.
import AppKit

typealias Json = [String: Any]
extension Dictionary where Key == String, Value == Any {
    func text(_ k: String) -> String { return self[k] as? String ?? "" }
    func flag(_ k: String) -> Bool { return self[k] as? Bool ?? false }
    func number(_ k: String) -> Double? { return (self[k] as? NSNumber)?.doubleValue }
    func int(_ k: String) -> Int { return (self[k] as? NSNumber)?.intValue ?? 0 }
    func list(_ k: String) -> [Json] { return self[k] as? [Json] ?? [] }
    func part(_ k: String) -> Json? { return self[k] as? Json }
}
/** The same value always gives the same text: used to see what has changed. */
func shape(_ v: Any) -> String {
    guard let d = try? JSONSerialization.data(withJSONObject: [v], options: [.sortedKeys]) else { return "" }
    return String(data: d, encoding: .utf8) ?? ""
}

func hex(_ s: String) -> NSColor {
    let v = UInt32(s.dropFirst(), radix: 16) ?? 0
    return NSColor(srgbRed: CGFloat(v >> 16 & 255) / 255, green: CGFloat(v >> 8 & 255) / 255, blue: CGFloat(v & 255) / 255, alpha: 1)
}
struct Theme {
    let dark: Bool, bg, panel, soft, text, muted, accent, accentSoft, border, strong, ok, bad, warn: NSColor
    static let light = Theme(dark: false, bg: hex("#ffffff"), panel: hex("#ffffff"), soft: hex("#f6f7f9"), text: hex("#0b1220"), muted: hex("#566074"), accent: hex("#1f5eff"), accentSoft: hex("#eaf0ff"),
                             border: hex("#e2e6ec"), strong: hex("#cfd5df"), ok: hex("#0f7b4f"), bad: hex("#c2352f"), warn: hex("#9a5b00"))
    static let night = Theme(dark: true, bg: hex("#0a0e16"), panel: hex("#101623"), soft: hex("#131a29"), text: hex("#e9edf5"), muted: hex("#a3adbf"), accent: hex("#6d9aff"), accentSoft: hex("#17233f"),
                             border: hex("#212b3e"), strong: hex("#33405a"), ok: hex("#45c48d"), bad: hex("#ff8a80"), warn: hex("#e8b45a"))
}
var theme = Theme.light

// ------------------------------------------------------------------------------------- drawing orders

/** Carries out the drawing orders of the core: the list is explained in apps/README.md. */
func play(_ v: UnsafePointer<Float>, _ count: Int, _ c: CGContext, text: ((Int, CGPoint, CGFloat, Bool, CGFloat, NSColor) -> Void)? = nil) {
    var i = 0, clips = 0
    let space = CGColorSpace(name: CGColorSpace.sRGB)!
    func g(_ k: Int) -> CGFloat { return CGFloat(v[i + k]) }
    func p(_ k: Int) -> CGPoint { return CGPoint(x: g(k), y: g(k + 1)) }
    func colour(_ k: Int) -> CGColor { return CGColor(colorSpace: space, components: [g(k), g(k + 1), g(k + 2), g(k + 3)])! }
    var path = CGMutablePath()
    c.setLineCap(.round)
    c.setLineJoin(.round)
    while i < count {
        switch Int(v[i]) {
        case 1: path = CGMutablePath(); i += 1
        case 2: path.move(to: p(1)); i += 3
        case 3: path.addLine(to: p(1)); i += 3
        case 4: path.addQuadCurve(to: p(3), control: p(1)); i += 5
        case 5: path.addCurve(to: p(5), control1: p(1), control2: p(3)); i += 7
        case 6: path.closeSubpath(); i += 1
        case 7: c.addPath(path); c.setFillColor(colour(1)); c.fillPath(); i += 5
        case 8: c.addPath(path); c.setLineWidth(g(1)); c.setStrokeColor(colour(2)); c.strokePath(); i += 6
        case 9:
            let n = Int(v[i + 7])
            var at: [CGFloat] = [], colours: [CGColor] = []
            for k in 0..<n { at.append(g(8 + k * 5)); colours.append(colour(9 + k * 5)) }
            c.saveGState()
            c.addPath(path)
            c.clip()
            if let grad = CGGradient(colorsSpace: space, colors: colours as CFArray, locations: at) {
                c.drawRadialGradient(grad, startCenter: p(1), startRadius: g(3), endCenter: p(4), endRadius: g(6), options: [.drawsBeforeStartLocation, .drawsAfterEndLocation])
            }
            c.restoreGState()
            i += 8 + n * 5
        case 10: c.saveGState(); c.addPath(path); c.clip(); clips += 1; i += 1
        case 11: if clips > 0 { c.restoreGState(); clips -= 1 }; i += 1
        case 12:
            let q = colour(7), k = Int(v[i + 1]), at = p(2), size = g(4), bold = v[i + 5] > 0, width = g(6)
            text?(k, at, size, bold, width, NSColor(cgColor: q) ?? .black)
            i += 11
        default: return
        }
    }
}
func drawIcon(_ name: String, _ r: CGRect, _ colour: NSColor) {
    guard let c = NSGraphicsContext.current?.cgContext, let s = colour.usingColorSpace(.sRGB) else { return }
    var n = 0
    guard let v = vd_icon(name, Float(min(r.width, r.height)), Float(s.redComponent), Float(s.greenComponent), Float(s.blueComponent), &n) else { return }
    c.saveGState()
    c.translateBy(x: r.minX, y: r.minY)
    c.setAlpha(s.alphaComponent)
    play(v, n, c)
    c.restoreGState()
}

// --------------------------------------------------------------------------------------------- layout

/** Everything here can say how tall it is when the width is known. */
protocol Sized: NSView { func fit(_ width: CGFloat) -> CGFloat }

class Flipped: NSView { override var isFlipped: Bool { return true } }

/** One thing under the other. */
final class Column: Flipped, Sized {
    var items: [Sized] = []
    var gap: CGFloat
    var gaps: [ObjectIdentifier: CGFloat] = [:]
    init(_ gap: CGFloat, _ items: [Sized] = []) { self.gap = gap; super.init(frame: .zero); items.forEach { add($0) } }
    required init?(coder: NSCoder) { fatalError() }
    func add(_ v: Sized, after: CGFloat? = nil) { items.append(v); if let g = after { gaps[ObjectIdentifier(v)] = g }; addSubview(v) }
    func fit(_ width: CGFloat) -> CGFloat { return place(width, false) }
    private func place(_ width: CGFloat, _ really: Bool) -> CGFloat {
        var y: CGFloat = 0, last: CGFloat = 0
        for v in items where !v.isHidden {
            let h = v.fit(width)
            if really { v.frame = CGRect(x: 0, y: y, width: width, height: h) }
            last = gaps[ObjectIdentifier(v)] ?? gap
            y += h + last
        }
        return max(0, y - last)
    }
    override func layout() { super.layout(); _ = place(bounds.width, true) }
}
/** Things side by side, that go on a new line when they do not fit. */
final class Row: Flipped, Sized, Wide {
    var wide: CGFloat { return items.reduce(-gap) { $0 + $1.wide + gap } }
    var items: [Sized & Wide] = []
    var gap: CGFloat = 8
    var right = false, equal = false
    init(_ items: [Sized & Wide], gap: CGFloat = 8, right: Bool = false, equal: Bool = false) { super.init(frame: .zero); self.items = items; self.gap = gap; self.right = right; self.equal = equal; items.forEach { addSubview($0) } }
    required init?(coder: NSCoder) { fatalError() }
    func fit(_ width: CGFloat) -> CGFloat { return place(width, false) }
    private func place(_ width: CGFloat, _ really: Bool) -> CGFloat {
        var y: CGFloat = 0, line: [(Sized & Wide, CGFloat)] = [], used: CGFloat = 0
        func end() {
            if line.isEmpty { return }
            let h = line.map { $0.0.fit($0.1) }.max() ?? 0
            var x = right ? width - used : 0
            if really { for (v, w) in line { let k = v.fit(w); v.frame = CGRect(x: x, y: y + (h - k) / 2, width: w, height: k); x += w + gap } }
            y += h + gap
            line = []
            used = 0
        }
        let same = equal && !items.isEmpty ? (width - gap * CGFloat(items.count - 1)) / CGFloat(items.count) : 0
        for v in items where !v.isHidden {
            let w = equal ? same : min(width, v.wide)
            if !line.isEmpty && used + gap + w > width + 0.5 { end() }
            used += (line.isEmpty ? 0 : gap) + w
            line.append((v, w))
        }
        end()
        return max(0, y - gap)
    }
    override func layout() { super.layout(); _ = place(bounds.width, true) }
}
/** Two or more equal columns. */
final class Grid: Flipped, Sized {
    let items: [Sized], columns: Int
    init(_ items: [Sized], _ columns: Int) { self.items = items; self.columns = columns; super.init(frame: .zero); items.forEach { addSubview($0) } }
    required init?(coder: NSCoder) { fatalError() }
    func fit(_ width: CGFloat) -> CGFloat { return place(width, false) }
    private func place(_ width: CGFloat, _ really: Bool) -> CGFloat {
        let w = (width - 8 * CGFloat(columns - 1)) / CGFloat(columns)
        var y: CGFloat = 0, k = 0
        while k < items.count {
            let line = items[k..<min(k + columns, items.count)], h = line.map { $0.fit(w) }.max() ?? 0
            if really { for (n, v) in line.enumerated() { v.frame = CGRect(x: CGFloat(n) * (w + 8), y: y, width: w, height: h) } }
            y += h + 8
            k += columns
        }
        return max(0, y - 8)
    }
    override func layout() { super.layout(); _ = place(bounds.width, true) }
}
protocol Wide { var wide: CGFloat { get } }

/** A coloured frame around something. */
final class Box: Flipped, Sized, Wide {
    var inside: Sized, pad: NSEdgeInsets, radius: CGFloat, fill: NSColor, line: NSColor?
    init(_ inside: Sized, pad: CGFloat = 12, side: CGFloat? = nil, radius: CGFloat = 10, fill: NSColor, line: NSColor? = nil) {
        self.inside = inside
        self.pad = NSEdgeInsets(top: pad, left: side ?? pad, bottom: pad, right: side ?? pad)
        self.radius = radius; self.fill = fill; self.line = line
        super.init(frame: .zero)
        addSubview(inside)
    }
    required init?(coder: NSCoder) { fatalError() }
    var wide: CGFloat { return ((inside as? Wide)?.wide ?? 100) + pad.left + pad.right }
    func fit(_ width: CGFloat) -> CGFloat { return inside.fit(width - pad.left - pad.right) + pad.top + pad.bottom }
    override func layout() { super.layout(); inside.frame = CGRect(x: pad.left, y: pad.top, width: bounds.width - pad.left - pad.right, height: bounds.height - pad.top - pad.bottom) }
    override func draw(_ r: NSRect) {
        let p = NSBezierPath(roundedRect: bounds.insetBy(dx: 0.5, dy: 0.5), xRadius: radius, yRadius: radius)
        fill.setFill(); p.fill()
        if let l = line { l.setStroke(); p.stroke() }
    }
}
final class Rule: NSView, Sized {
    func fit(_ width: CGFloat) -> CGFloat { return 1 }
    override func draw(_ r: NSRect) { theme.border.setFill(); bounds.fill() }
}

// --------------------------------------------------------------------------------------------- pieces

final class Label: NSTextField, Sized, Wide {
    private let lines: Int
    init(_ s: String, _ size: CGFloat = 13, _ weight: NSFont.Weight = .regular, _ colour: NSColor? = nil, lines: Int = 0, center: Bool = false, mono: Bool = false) {
        self.lines = lines
        super.init(frame: .zero)
        isEditable = false; isBordered = false; drawsBackground = false
        font = mono ? .monospacedDigitSystemFont(ofSize: size, weight: weight) : .systemFont(ofSize: size, weight: weight)
        textColor = colour ?? theme.text
        alignment = center ? .center : .natural
        cell?.wraps = lines != 1
        cell?.isScrollable = false
        lineBreakMode = lines == 1 ? .byTruncatingTail : .byWordWrapping
        maximumNumberOfLines = lines
        stringValue = s
    }
    required init?(coder: NSCoder) { fatalError() }
    var wide: CGFloat { return ceil(cell?.cellSize(forBounds: CGRect(x: 0, y: 0, width: 4000, height: 4000)).width ?? 0) + 1 }
    func fit(_ width: CGFloat) -> CGFloat {
        let h = ceil(cell?.cellSize(forBounds: CGRect(x: 0, y: 0, width: max(10, width), height: 100000)).height ?? 0)
        guard lines > 0, let f = font else { return h }
        return min(h, ceil((f.ascender - f.descender + f.leading) * CGFloat(lines)) + 2)
    }
    func set(_ s: String) { if stringValue != s { stringValue = s } }
}

final class Button: NSButton, Sized, Wide {
    enum Look { case outline, primary, bad, link, icon, card, dock, mode }
    let look: Look, icon: String
    var on = false { didSet { needsDisplay = true } }
    private var over = false { didSet { needsDisplay = true } }
    private let press: () -> Void
    init(_ id: String, _ title: String, icon: String = "", _ look: Look = .outline, press: @escaping () -> Void) {
        self.look = look; self.icon = icon; self.press = press
        super.init(frame: .zero)
        self.title = title
        isBordered = false
        focusRingType = .exterior
        identifier = NSUserInterfaceItemIdentifier(id)
        setAccessibilityLabel(title)
        if look == .icon { toolTip = title }
        if look == .mode { setAccessibilityRole(.radioButton) }
        target = self
        action = #selector(pressed)
    }
    required init?(coder: NSCoder) { fatalError() }
    @objc private func pressed() { press() }
    override var acceptsFirstResponder: Bool { return true }
    private var type: NSFont { return .systemFont(ofSize: look == .link ? 12.5 : look == .mode ? 12.5 : 13.5, weight: .semibold) }
    private var words: CGFloat { return ceil((title as NSString).size(withAttributes: [.font: type]).width) }
    var wide: CGFloat {
        switch look {
        case .icon: return 32
        case .link: return words + 14
        default: return words + (icon.isEmpty ? 0 : 23) + (title.isEmpty ? 24 : 30)
        }
    }
    func fit(_ width: CGFloat) -> CGFloat { return look == .dock ? 42 : look == .icon ? 32 : look == .link ? 22 : look == .card ? 54 : look == .mode ? 32 : 36 }
    override func drawFocusRingMask() { NSBezierPath(roundedRect: bounds, xRadius: 9, yRadius: 9).fill() }
    override var focusRingMaskBounds: NSRect { return bounds }
    override func updateTrackingAreas() {
        trackingAreas.forEach(removeTrackingArea)
        addTrackingArea(NSTrackingArea(rect: bounds, options: [.mouseEnteredAndExited, .activeInActiveApp, .inVisibleRect], owner: self, userInfo: nil))
        super.updateTrackingAreas()
    }
    override func mouseEntered(with e: NSEvent) { over = true }
    override func mouseExited(with e: NSEvent) { over = false }
    override func resetCursorRects() { addCursorRect(bounds, cursor: .pointingHand) }
    override func draw(_ r: NSRect) {
        let down = isHighlighted, b = bounds.insetBy(dx: 0.5, dy: 0.5), p = NSBezierPath(roundedRect: b, xRadius: look == .mode ? 6 : 9, yRadius: look == .mode ? 6 : 9)
        var ink = theme.text, ic = theme.accent
        switch look {
        case .primary:
            let base = hex("#1f5eff")
            (down ? hex("#123a9f") : over ? hex("#1747c9") : base).setFill(); p.fill(); ink = .white; ic = .white
        case .outline, .card, .dock, .bad:
            (down ? theme.soft : theme.panel).setFill(); p.fill()
            (over ? (look == .bad ? theme.bad : theme.accent) : theme.strong).setStroke(); p.stroke()
            if look == .bad { ink = theme.bad; ic = theme.bad } else if over { ink = theme.accent }
        case .icon: if over || down { theme.soft.setFill(); p.fill() }; ic = over ? theme.text : theme.muted
        case .link: ink = theme.accent
        case .mode:
            if on { theme.panel.setFill(); p.fill(); theme.strong.setStroke(); p.stroke(); ink = theme.accent } else { ink = over ? theme.text : theme.muted }
        }
        if !isEnabled { ink = ink.withAlphaComponent(0.4); ic = ic.withAlphaComponent(0.4) }
        let s: CGFloat = look == .icon ? 15 : 15
        if look == .icon || title.isEmpty { drawIcon(icon, CGRect(x: bounds.midX - s / 2, y: bounds.midY - s / 2, width: s, height: s), ic); return }
        let total = words + (icon.isEmpty ? 0 : 23)
        var x = look == .card ? 14 : max(6, bounds.midX - total / 2)
        if look == .link { x = 3 }
        if !icon.isEmpty { drawIcon(icon, CGRect(x: x, y: bounds.midY - s / 2, width: s, height: s), ic); x += 23 }
        let style = NSMutableParagraphStyle()
        style.lineBreakMode = look == .card ? .byWordWrapping : .byTruncatingTail
        let a: [NSAttributedString.Key: Any] = [.font: type, .foregroundColor: ink, .paragraphStyle: style]
        let room = CGSize(width: bounds.width - x - 6, height: look == .card ? 44 : 22)
        let h = ceil((title as NSString).boundingRect(with: room, options: [.usesLineFragmentOrigin], attributes: a).height)
        (title as NSString).draw(with: CGRect(x: x, y: bounds.midY - h / 2, width: room.width, height: h), options: [.usesLineFragmentOrigin, .truncatesLastVisibleLine], attributes: a)
    }
}

final class Switch: NSButton, Sized, Wide {
    private let change: (Bool) -> Void
    init(_ id: String, _ on: Bool, _ label: String, change: @escaping (Bool) -> Void) {
        self.change = change
        super.init(frame: .zero)
        setButtonType(.switch)
        title = ""
        state = on ? .on : .off
        identifier = NSUserInterfaceItemIdentifier(id)
        setAccessibilityLabel(label)
        target = self
        action = #selector(flip)
    }
    required init?(coder: NSCoder) { fatalError() }
    @objc private func flip() { needsDisplay = true; change(state == .on) }
    var wide: CGFloat { return 44 }
    func fit(_ width: CGFloat) -> CGFloat { return 26 }
    override var focusRingMaskBounds: NSRect { return bounds }
    override func drawFocusRingMask() { NSBezierPath(roundedRect: bounds, xRadius: 13, yRadius: 13).fill() }
    override func resetCursorRects() { addCursorRect(bounds, cursor: .pointingHand) }
    override func draw(_ r: NSRect) {
        (state == .on ? hex("#0f7b4f") : theme.strong).setFill()
        NSBezierPath(roundedRect: bounds, xRadius: bounds.height / 2, yRadius: bounds.height / 2).fill()
        NSColor.white.setFill()
        let s = bounds.height - 6
        NSBezierPath(ovalIn: CGRect(x: state == .on ? bounds.width - s - 3 : 3, y: 3, width: s, height: s)).fill()
    }
}

/** A line to write on, with an optional eye that shows a password. */
final class Field: Flipped, Sized, Wide, NSTextFieldDelegate {
    let input: NSTextField
    private var eye: Button?
    private let secret: NSSecureTextField?, clear: NSTextField
    private let change: (String) -> Void, done: () -> Void
    private let max: Int
    var wrong = false { didSet { needsDisplay = true } }
    var value: String { return current.stringValue }
    private var current: NSTextField { return secret?.isHidden == false ? secret! : clear }
    var wide: CGFloat { return 150 }
    init(_ id: String, _ value: String, _ placeholder: String, label: String, max: Int = 200, secret hidden: Bool = false, show: String = "", change: @escaping (String) -> Void, done: @escaping () -> Void) {
        let plain = NSTextField(string: value), covered = hidden ? NSSecureTextField(string: value) : nil
        clear = plain
        secret = covered
        input = covered ?? plain
        self.change = change; self.done = done; self.max = max
        super.init(frame: .zero)
        let both: [NSTextField] = covered.map { [plain, $0] } ?? [plain]
        for f in both {
            f.isBordered = false; f.drawsBackground = false; f.focusRingType = .none
            f.font = .systemFont(ofSize: 14)
            f.textColor = theme.text
            f.placeholderAttributedString = NSAttributedString(string: placeholder, attributes: [.foregroundColor: theme.muted, .font: NSFont.systemFont(ofSize: 14)])
            f.cell?.isScrollable = true
            f.cell?.wraps = false
            f.delegate = self
            f.setAccessibilityLabel(label)
            f.identifier = NSUserInterfaceItemIdentifier(id)
            addSubview(f)
        }
        if let s = secret {
            clear.isHidden = true
            let e = Button(id + ".eye", show, icon: "eye", .icon) { [weak self] in
                guard let me = self else { return }
                let from = me.current, to = from === s ? me.clear : s
                to.stringValue = from.stringValue
                from.isHidden = true; to.isHidden = false
                me.window?.makeFirstResponder(to)
            }
            eye = e
            addSubview(e)
        }
    }
    required init?(coder: NSCoder) { fatalError() }
    func empty() { clear.stringValue = ""; secret?.stringValue = "" }
    func fit(_ width: CGFloat) -> CGFloat { return 38 }
    override func layout() {
        super.layout()
        let right: CGFloat = eye == nil ? 10 : 40
        for f in [clear, secret].compactMap({ $0 }) { f.frame = CGRect(x: 9, y: 10, width: bounds.width - 9 - right, height: 20) }
        eye?.frame = CGRect(x: bounds.width - 36, y: 3, width: 32, height: 32)
    }
    override func draw(_ r: NSRect) {
        let p = NSBezierPath(roundedRect: bounds.insetBy(dx: 0.5, dy: 0.5), xRadius: 8, yRadius: 8)
        theme.panel.setFill(); p.fill()
        let active = (window?.firstResponder as? NSText)?.delegate.map { $0 === clear || $0 === secret } ?? false
        (wrong ? theme.bad : active ? theme.accent : theme.strong).setStroke()
        p.lineWidth = active || wrong ? 2 : 1
        p.stroke()
    }
    override func mouseDown(with e: NSEvent) { window?.makeFirstResponder(current) }
    func controlTextDidBeginEditing(_ n: Notification) { needsDisplay = true }
    func controlTextDidEndEditing(_ n: Notification) { needsDisplay = true }
    func controlTextDidChange(_ n: Notification) {
        needsDisplay = true
        if current.stringValue.count > max { current.stringValue = String(current.stringValue.prefix(max)) }
        wrong = false
        change(current.stringValue)
    }
    func control(_ c: NSControl, textView: NSTextView, doCommandBy s: Selector) -> Bool {
        if s == #selector(NSResponder.insertNewline(_:)) { done(); return true }
        return false
    }
}

/** Several lines to write on. */
final class Area: Flipped, Sized {
    private let scroll = NSTextView.scrollableTextView()
    var view: NSTextView { return scroll.documentView as! NSTextView }
    init(_ id: String, _ value: String, label: String) {
        super.init(frame: .zero)
        view.string = value
        view.font = .systemFont(ofSize: 14)
        view.textColor = theme.text
        view.insertionPointColor = theme.text
        view.drawsBackground = false
        view.isRichText = false
        view.allowsUndo = true
        view.isAutomaticQuoteSubstitutionEnabled = false
        view.isAutomaticDashSubstitutionEnabled = false
        view.textContainerInset = NSSize(width: 4, height: 8)
        view.identifier = NSUserInterfaceItemIdentifier(id)
        view.setAccessibilityLabel(label)
        scroll.drawsBackground = false
        scroll.borderType = .noBorder
        addSubview(scroll)
    }
    required init?(coder: NSCoder) { fatalError() }
    func fit(_ width: CGFloat) -> CGFloat { return 150 }
    override func layout() { super.layout(); scroll.frame = bounds.insetBy(dx: 2, dy: 2) }
    override func draw(_ r: NSRect) {
        let p = NSBezierPath(roundedRect: bounds.insetBy(dx: 0.5, dy: 0.5), xRadius: 8, yRadius: 8)
        theme.panel.setFill(); p.fill(); theme.strong.setStroke(); p.stroke()
    }
}

final class Choice: NSPopUpButton, Sized, Wide {
    private let values: [String], change: (String) -> Void
    init(_ id: String, _ options: [[String]], _ value: String, _ label: String, change: @escaping (String) -> Void) {
        values = options.map { $0.first ?? "" }
        self.change = change
        super.init(frame: .zero, pullsDown: false)
        for o in options { menu?.addItem(NSMenuItem(title: o.last ?? "", action: nil, keyEquivalent: "")) }
        selectItem(at: Swift.max(0, values.firstIndex(of: value) ?? 0))
        controlSize = .large
        font = .systemFont(ofSize: 13.5)
        identifier = NSUserInterfaceItemIdentifier(id)
        setAccessibilityLabel(label)
        target = self
        action = #selector(chosen)
    }
    required init?(coder: NSCoder) { fatalError() }
    var value: String { return indexOfSelectedItem >= 0 ? values[indexOfSelectedItem] : "" }
    @objc private func chosen() { change(value) }
    var wide: CGFloat { return intrinsicContentSize.width + 26 }
    func fit(_ width: CGFloat) -> CGFloat { return 32 }
}

/** A round sign with an icon, or a small picture. */
final class Sign: NSView, Sized, Wide {
    private let icon: String, colour: NSColor, size: CGFloat, image: NSImage?
    init(_ icon: String, _ colour: NSColor, _ size: CGFloat, image: NSImage? = nil) { self.icon = icon; self.colour = colour; self.size = size; self.image = image; super.init(frame: .zero) }
    required init?(coder: NSCoder) { fatalError() }
    override var isFlipped: Bool { return true }
    var wide: CGFloat { return size }
    func fit(_ width: CGFloat) -> CGFloat { return size }
    override func draw(_ r: NSRect) {
        let b = CGRect(x: 0, y: bounds.midY - size / 2, width: size, height: size), p = NSBezierPath(ovalIn: b)
        colour.setFill(); p.fill()
        if let i = image, i.size.width > 0, i.size.height > 0 {
            NSGraphicsContext.saveGraphicsState()
            p.addClip()
            let k = max(size / i.size.width, size / i.size.height), w = i.size.width * k, h = i.size.height * k
            i.draw(in: CGRect(x: b.midX - w / 2, y: b.midY - h / 2, width: w, height: h), from: .zero, operation: .sourceOver, fraction: 1, respectFlipped: true, hints: nil)
            NSGraphicsContext.restoreGraphicsState()
        } else { let s = size * 0.4; drawIcon(icon, CGRect(x: b.midX - s / 2, y: b.midY - s / 2, width: s, height: s), .white) }
    }
}
/** A small icon in line with the words. */
final class Mark: NSView, Sized, Wide {
    private let icon: String, colour: NSColor, size: CGFloat
    init(_ icon: String, _ colour: NSColor, _ size: CGFloat = 14) { self.icon = icon; self.colour = colour; self.size = size; super.init(frame: .zero) }
    required init?(coder: NSCoder) { fatalError() }
    override var isFlipped: Bool { return true }
    var wide: CGFloat { return size + 4 }
    func fit(_ width: CGFloat) -> CGFloat { return size + 4 }
    override func draw(_ r: NSRect) { drawIcon(icon, CGRect(x: 2, y: bounds.midY - size / 2, width: size, height: size), colour) }
}
/** Something fixed on the left, something that fills, something fixed on the right. */
final class Line: Flipped, Sized {
    private let left: (Sized & Wide)?, middle: Sized, right: (Sized & Wide)?, gap: CGFloat, top: Bool
    init(_ left: (Sized & Wide)?, _ middle: Sized, _ right: (Sized & Wide)? = nil, gap: CGFloat = 12, top: Bool = false) {
        self.left = left; self.middle = middle; self.right = right; self.gap = gap; self.top = top
        super.init(frame: .zero)
        for v in [left, middle, right].compactMap({ $0 }) { addSubview(v) }
    }
    required init?(coder: NSCoder) { fatalError() }
    private func sides() -> (CGFloat, CGFloat) { return (left.map { $0.wide + gap } ?? 0, right.map { $0.wide + gap } ?? 0) }
    func fit(_ width: CGFloat) -> CGFloat { let (a, b) = sides(); return max(middle.fit(width - a - b), left.map { $0.fit($0.wide) } ?? 0, right.map { $0.fit($0.wide) } ?? 0) }
    override func layout() {
        super.layout()
        let (a, b) = sides(), w = bounds.width, m = middle.fit(w - a - b)
        middle.frame = CGRect(x: a, y: top ? 0 : (bounds.height - m) / 2, width: w - a - b, height: m)
        if let l = left { let h = l.fit(l.wide); l.frame = CGRect(x: 0, y: top ? 0 : (bounds.height - h) / 2, width: l.wide, height: h) }
        if let r = right { let h = r.fit(r.wide); r.frame = CGRect(x: w - r.wide, y: top ? 0 : (bounds.height - h) / 2, width: r.wide, height: h) }
    }
}
final class Bar: NSView, Sized {
    var part: Double = 0 { didSet { if part != oldValue { needsDisplay = true; setAccessibilityValue(NSNumber(value: part)) } } }
    private let colour: NSColor
    init(_ colour: NSColor) { self.colour = colour; super.init(frame: .zero); setAccessibilityElement(true); setAccessibilityRole(.progressIndicator); setAccessibilityMinValue(0); setAccessibilityMaxValue(1) }
    required init?(coder: NSCoder) { fatalError() }
    func fit(_ width: CGFloat) -> CGFloat { return 7 }
    override func draw(_ r: NSRect) {
        let all = NSBezierPath(roundedRect: bounds, xRadius: 3.5, yRadius: 3.5)
        theme.border.setFill(); all.fill()
        all.addClip()
        colour.setFill()
        CGRect(x: 0, y: 0, width: bounds.width * CGFloat(min(1, max(0, part))), height: bounds.height).fill()
    }
}
final class Qr: NSView, Sized, Wide {
    private let size: Int, cells: [Character]
    init(_ size: Int, _ cells: String, _ label: String) { self.size = size; self.cells = Array(cells); super.init(frame: .zero); setAccessibilityElement(true); setAccessibilityRole(.image); setAccessibilityLabel(label) }
    required init?(coder: NSCoder) { fatalError() }
    override var isFlipped: Bool { return true }
    var wide: CGFloat { return 224 }
    func fit(_ width: CGFloat) -> CGFloat { return 224 }
    override func draw(_ r: NSRect) {
        NSColor.white.setFill()
        let all = NSBezierPath(roundedRect: bounds, xRadius: 12, yRadius: 12)
        all.fill()
        if !theme.dark { theme.strong.setStroke(); all.stroke() }
        let s = floor((bounds.width - 24) * 2 / CGFloat(size)) / 2, o = (bounds.width - s * CGFloat(size)) / 2
        hex("#0b1220").setFill()
        NSGraphicsContext.current?.shouldAntialias = false
        for y in 0..<size { for x in 0..<size where y * size + x < cells.count && cells[y * size + x] == "1" { CGRect(x: o + CGFloat(x) * s, y: o + CGFloat(y) * s, width: s, height: s).fill() } }
    }
}
/** The colours of the bubble. */
final class Colours: Flipped, Sized {
    private var buttons: [NSButton] = []
    private let change: (Int) -> Void
    final class Dot: NSButton {
        var colour = NSColor.black, on = false
        override func draw(_ r: NSRect) {
            if on { theme.text.setStroke(); let p = NSBezierPath(ovalIn: bounds.insetBy(dx: 1.5, dy: 1.5)); p.lineWidth = 2; p.stroke() }
            colour.setFill(); NSBezierPath(ovalIn: bounds.insetBy(dx: 5.5, dy: 5.5)).fill()
        }
    }
    init(_ colours: [String], _ value: Int, _ label: String, change: @escaping (Int) -> Void) {
        self.change = change
        super.init(frame: .zero)
        for (k, c) in colours.enumerated() {
            let b = Dot()
            b.colour = hex(c); b.on = k == value; b.isBordered = false; b.title = ""; b.tag = k
            b.identifier = NSUserInterfaceItemIdentifier("sheet.color.\(k)")
            b.setAccessibilityLabel("\(label) \(k + 1)")
            b.target = self; b.action = #selector(pick(_:))
            buttons.append(b)
            addSubview(b)
        }
    }
    required init?(coder: NSCoder) { fatalError() }
    @objc private func pick(_ b: NSButton) { for case let d as Dot in buttons { d.on = d === b; d.needsDisplay = true }; change(b.tag) }
    func fit(_ width: CGFloat) -> CGFloat { return 40 }
    override func layout() { super.layout(); for (k, b) in buttons.enumerated() { b.frame = CGRect(x: CGFloat(k) * 48, y: 0, width: 40, height: 40) } }
}
/** Something long that scrolls, always as wide as its place. */
final class Scroll: NSScrollView {
    private let inside: Sized, pad: CGFloat
    private final class Page: Flipped {}
    private let page = Page()
    private let head: CGFloat
    init(_ inside: Sized, pad: CGFloat, head: CGFloat? = nil) {
        self.inside = inside; self.pad = pad; self.head = head ?? pad
        super.init(frame: .zero)
        drawsBackground = false
        hasVerticalScroller = true
        scrollerStyle = .overlay
        autohidesScrollers = true
        page.addSubview(inside)
        documentView = page
    }
    required init?(coder: NSCoder) { fatalError() }
    func arrange() {
        let w = contentSize.width, h = inside.fit(w - pad * 2)
        inside.frame = CGRect(x: pad, y: head, width: w - pad * 2, height: h)
        page.frame = CGRect(x: 0, y: 0, width: w, height: max(h + pad + head, contentSize.height))
        inside.needsLayout = true
    }
    override func layout() { super.layout(); arrange() }
}

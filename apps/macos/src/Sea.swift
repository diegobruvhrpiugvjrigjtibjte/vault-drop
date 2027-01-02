// The sea of bubbles: shows the picture made by the core and takes the files dropped on it.
import AppKit

final class Sea: Flipped {
    private let core: Core
    private var timer: Timer?
    var bottom: CGFloat = 78
    var empty: () -> Bool = { true }
    private var drag = false { didSet { if drag != oldValue { needsDisplay = true; dragging?(drag) } } }
    var dragging: ((Bool) -> Void)?
    private var down: String?
    private var words: [String: (NSAttributedString, CGSize)] = [:]
    private var awake = 0

    init(_ core: Core) {
        self.core = core
        super.init(frame: .zero)
        registerForDraggedTypes([.fileURL] + NSFilePromiseReceiver.readableDraggedTypes.map { NSPasteboard.PasteboardType($0) })
        setAccessibilityElement(true)
        setAccessibilityRole(.image)
        setAccessibilityLabel("Vault Drop")
    }
    required init?(coder: NSCoder) { fatalError() }

    func run(_ on: Bool) {
        if on == (timer != nil) { return }
        timer?.invalidate()
        timer = nil
        if !on { return }
        let t = Timer(timeInterval: 1 / 60, repeats: true) { [weak self] _ in self?.needsDisplay = true }
        t.tolerance = 0.002
        RunLoop.main.add(t, forMode: .common)
        timer = t
    }
    override func draw(_ r: NSRect) {
        guard let c = NSGraphicsContext.current?.cgContext else { return }
        let low = NSColor(srgbRed: 0.12, green: 0.37, blue: 1, alpha: 1)
        NSGradient(starting: theme.bg, ending: theme.bg.blended(withFraction: 0.05, of: low) ?? theme.bg)?.draw(in: bounds, angle: 90)
        core.frame(bounds.size, bottom: bottom, calm: NSWorkspace.shared.accessibilityDisplayShouldReduceMotion, c) { [weak self] s, at, size, bold, width, colour in
            self?.write(s, at, size, bold, width, colour)
        }
        if drag { theme.accent.setStroke(); let p = NSBezierPath(rect: bounds.insetBy(dx: 1.5, dy: 1.5)); p.lineWidth = 3; p.stroke() }
    }
    private func write(_ s: String, _ at: CGPoint, _ size: CGFloat, _ bold: Bool, _ width: CGFloat, _ colour: NSColor) {
        let key = "\(s)|\(size)|\(bold)|\(width)|\(colour.redComponent)|\(colour.greenComponent)|\(colour.alphaComponent)"
        if words.count > 300 { words = [:] }
        let w: (NSAttributedString, CGSize)
        if let old = words[key] { w = old } else {
            let style = NSMutableParagraphStyle()
            style.lineBreakMode = .byTruncatingTail
            let a = NSAttributedString(string: s, attributes: [.font: NSFont.systemFont(ofSize: size, weight: bold ? .semibold : .medium), .foregroundColor: colour, .paragraphStyle: style])
            let b = a.boundingRect(with: CGSize(width: 2000, height: 100), options: [.usesLineFragmentOrigin])
            w = (a, CGSize(width: min(width > 0 ? width : 2000, ceil(b.width) + 1), height: ceil(b.height)))
            words[key] = w
        }
        w.0.draw(with: CGRect(x: at.x - w.1.width / 2, y: at.y - w.1.height / 2, width: w.1.width, height: w.1.height), options: [.usesLineFragmentOrigin, .truncatesLastVisibleLine])
    }

    // the mouse
    private func point(_ e: NSEvent) -> CGPoint { return convert(e.locationInWindow, from: nil) }
    override func updateTrackingAreas() {
        trackingAreas.forEach(removeTrackingArea)
        addTrackingArea(NSTrackingArea(rect: bounds, options: [.mouseMoved, .mouseEnteredAndExited, .activeInActiveApp, .inVisibleRect], owner: self, userInfo: nil))
        super.updateTrackingAreas()
    }
    override func mouseMoved(with e: NSEvent) { let id = hitTest(superview?.convert(e.locationInWindow, from: nil) ?? .zero) === self ? core.at(point(e)) : ""; core.hover(id); (id.isEmpty ? NSCursor.arrow : .pointingHand).set() }
    override func mouseExited(with e: NSEvent) { core.hover(""); NSCursor.arrow.set() }
    override func mouseDown(with e: NSEvent) { window?.makeFirstResponder(nil); down = core.at(point(e)) }
    override func mouseUp(with e: NSEvent) { let id = core.at(point(e)); if !id.isEmpty && id == down { core.send(["do": "tap", "id": id]) }; down = nil }

    // files held over the sea
    private func files(_ i: NSDraggingInfo) -> Int { return max(1, i.draggingPasteboard.pasteboardItems?.count ?? 1) }
    override func draggingEntered(_ i: NSDraggingInfo) -> NSDragOperation { return draggingUpdated(i) }
    override func draggingUpdated(_ i: NSDraggingInfo) -> NSDragOperation { drag = true; core.hold(true, convert(i.draggingLocation, from: nil), files(i)); return .copy }
    override func draggingExited(_ i: NSDraggingInfo?) { drag = false; core.hold(false, .zero, 0) }
    override func draggingEnded(_ i: NSDraggingInfo) { drag = false }
    override func performDragOperation(_ i: NSDraggingInfo) -> Bool {
        let to = core.hold(false, convert(i.draggingLocation, from: nil), files(i))
        drag = false
        return add(i.draggingPasteboard, to: to)
    }
    /** Files copied in the Finder, or promised by an app such as Photos and Mail, that writes them when asked. */
    @discardableResult func add(_ board: NSPasteboard, to: String = "") -> Bool {
        if let u = board.readObjects(forClasses: [NSURL.self], options: [.urlReadingFileURLsOnly: true]) as? [URL], !u.isEmpty {
            core.send(["do": "add", "paths": u.map { $0.path }, "to": to])
            return true
        }
        guard let promised = board.readObjects(forClasses: [NSFilePromiseReceiver.self], options: nil) as? [NSFilePromiseReceiver], !promised.isEmpty else { return false }
        let folder = URL(fileURLWithPath: NSTemporaryDirectory()).appendingPathComponent("vault-drop-" + UUID().uuidString)
        try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        let queue = OperationQueue(), group = DispatchGroup()
        var paths: [String] = []
        for p in promised {
            for _ in p.fileTypes { group.enter() }
            p.receivePromisedFiles(atDestination: folder, options: [:], operationQueue: queue) { url, error in
                DispatchQueue.main.async { if error == nil { paths.append(url.path) }; group.leave() }
            }
        }
        group.notify(queue: .main) { [core] in core.send(["do": "add", "paths": paths, "to": to]) }
        return true
    }
}

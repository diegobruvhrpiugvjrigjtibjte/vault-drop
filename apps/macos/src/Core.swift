// The core (apps/core) seen from Swift: commands go in, events come out on the main thread.
import AppKit

final class Core {
    private var drop: OpaquePointer?
    var event: (Json) -> Void = { _ in }
    var echo: ((String) -> Void)?

    init?(_ setup: Json) {
        guard let d = try? JSONSerialization.data(withJSONObject: setup), let s = String(data: d, encoding: .utf8) else { return nil }
        drop = vd_start(s, { text, context in
            guard let t = text, let c = context else { return }
            let said = String(cString: t)
            let me = Unmanaged<Core>.fromOpaque(c).takeUnretainedValue()
            DispatchQueue.main.async { me.hear(said) }
        }, Unmanaged.passRetained(self).toOpaque(), { text in
            guard let t = text else { return nil }
            return strdup(String(cString: t).precomposedStringWithCanonicalMapping)
        })
        if drop == nil { return nil }
    }
    private func hear(_ s: String) {
        echo?(s)
        if let j = (try? JSONSerialization.jsonObject(with: Data(s.utf8))) as? Json { event(j) }
    }
    func stop() { if let d = drop { drop = nil; vd_stop(d) } }
    func send(_ m: Json) { if let d = try? JSONSerialization.data(withJSONObject: m), let s = String(data: d, encoding: .utf8) { send(s) } }
    func send(_ s: String) { if let d = drop { vd_send(d, s) } }

    func at(_ p: CGPoint) -> String { return drop.map { String(cString: vd_at($0, Float(p.x), Float(p.y))) } ?? "" }
    func hover(_ id: String) { if let d = drop { vd_hover(d, id) } }
    @discardableResult func hold(_ on: Bool, _ p: CGPoint, _ files: Int) -> String { return drop.map { String(cString: vd_hold($0, on ? 1 : 0, Float(p.x), Float(p.y), Int32(files))) } ?? "" }
    func frame(_ size: CGSize, bottom: CGFloat, calm: Bool, _ c: CGContext, text: @escaping (String, CGPoint, CGFloat, Bool, CGFloat, NSColor) -> Void) {
        guard let d = drop else { return }
        var n = 0
        guard let v = vd_frame(d, Float(size.width), Float(size.height), Float(bottom), theme.dark ? 1 : 0, calm ? 1 : 0, &n) else { return }
        play(v, n, c) { k, at, size, bold, width, colour in text(String(cString: vd_frame_text(d, Int32(k))), at, size, bold, width, colour) }
    }
}
func sound(_ kind: String) -> NSSound? {
    var n = 0
    guard let b = vd_sound(kind, &n), n > 0 else { return nil }
    return NSSound(data: Data(bytes: b, count: n))
}

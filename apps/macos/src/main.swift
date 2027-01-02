// The window of Vault Drop for macOS. It shows the state written by the core and sends back what is pressed.
import AppKit
import Network
import UserNotifications

final class Root: Flipped {
    var arrange: () -> Void = {}
    override func layout() { super.layout(); arrange() }
    override func viewDidChangeEffectiveAppearance() { super.viewDidChangeEffectiveAppearance(); changed?() }
    var changed: (() -> Void)?
}
/** The dark glass behind a window: it keeps the clicks away from what is below. */
final class Shade: Flipped {
    var out: () -> Void = {}
    override func draw(_ r: NSRect) { NSColor(srgbRed: 8 / 255, green: 14 / 255, blue: 26 / 255, alpha: 0.45).setFill(); bounds.fill() }
    override func mouseDown(with e: NSEvent) { out() }
    override func mouseMoved(with e: NSEvent) {}
    override func resetCursorRects() { addCursorRect(bounds, cursor: .arrow) }
}
final class Panel: Flipped {
    override func draw(_ r: NSRect) { theme.bg.setFill(); bounds.fill(); theme.border.setFill(); CGRect(x: 0, y: 0, width: 1, height: bounds.height).fill() }
}
/** The frame of a window over the sea. */
final class Card: Flipped {
    override func draw(_ r: NSRect) {
        let p = NSBezierPath(roundedRect: bounds.insetBy(dx: 0.5, dy: 0.5), xRadius: 16, yRadius: 16)
        theme.panel.setFill(); p.fill(); theme.strong.setStroke(); p.stroke()
    }
    override func mouseDown(with e: NSEvent) {}
    override func resetCursorRects() { addCursorRect(bounds, cursor: .arrow) }
}
final class Led: NSView, Sized, Wide {
    var good = true { didSet { needsDisplay = true } }
    var wide: CGFloat { return 9 }
    func fit(_ width: CGFloat) -> CGFloat { return 9 }
    override func draw(_ r: NSRect) { (good ? theme.ok : theme.warn).setFill(); NSBezierPath(ovalIn: bounds).fill() }
}

final class App: NSObject, NSApplicationDelegate, NSWindowDelegate, NSMenuItemValidation, UNUserNotificationCenterDelegate {
    private var core: Core!
    private var window: NSWindow!
    private let root = Root()
    private var sea: Sea!
    private var state: Json = [:]
    private var waiting: [[String]] = []
    private var top: [NSView] = [], dock: Row?, hint: Label?, status: Label?, led: Led?, room: Row?, empty: Column?, tray: Box?, trayPassword: Field?
    private var panel: Panel?, scroll: Scroll?, panelTitle: Label?, panelClear: Button?, cards = Column(0)
    private var cardViews: [Int: CardView] = [:]
    private var shade: Shade?, sheet: Card?, sheetScroll: Scroll?, sheetTitle: Label?, sheetClose: Button?, sheetShape = ""
    private var values: [String: () -> String] = [:]
    private var toasts: [Box] = []
    private var shapes: [String: String] = [:]
    private var activity: NSObjectProtocol?, asleep: NSObjectProtocol?
    private var sounds: [String: NSSound] = [:]
    private var language = ""
    private let network = NWPathMonitor()
    private let drive = CommandLine.arguments.contains("--drive")
    private func L(_ en: String, _ it: String) -> String { return language == "it" ? it : en }

    func applicationDidFinishLaunching(_ n: Notification) {
        let files = FileManager.default, env = ProcessInfo.processInfo.environment
        let home = files.urls(for: .applicationSupportDirectory, in: .userDomainMask)[0].appendingPathComponent("Vault Drop").path
        let cache = files.urls(for: .cachesDirectory, in: .userDomainMask)[0].appendingPathComponent("com.vaultsemplice.drop/work").path
        let downloads = files.urls(for: .downloadsDirectory, in: .userDomainMask)[0].appendingPathComponent("Vault Drop").path
        var setup: Json = ["data": home, "cache": cache, "downloads": downloads, "kind": "laptop"]
        if drive { for (k, v) in ["VAULT_DROP_DIR": "", "VAULT_DROP_SERVER": "server", "VAULT_DROP_ORIGIN": "origin"] { if let x = env[k] { if v.isEmpty { setup["data"] = x + "/data"; setup["cache"] = x + "/cache"; setup["downloads"] = x + "/downloads" } else { setup[v] = x } } } }
        guard let c = Core(setup) else {
            let a = NSAlert()
            a.messageText = "Vault Drop cannot start: its folder cannot be written.\nVault Drop non parte: non può scrivere nella sua cartella."
            a.runModal()
            exit(1)
        }
        core = c
        core.event = { [weak self] in self?.hear($0) }
        window = NSWindow(contentRect: CGRect(x: 0, y: 0, width: 1060, height: 700), styleMask: [.titled, .closable, .miniaturizable, .resizable], backing: .buffered, defer: false)
        window.title = "Vault Drop"
        window.titlebarAppearsTransparent = true
        window.contentMinSize = NSSize(width: 680, height: 600)
        window.isReleasedWhenClosed = false
        window.tabbingMode = .disallowed
        window.delegate = self
        window.contentView = root
        window.center()
        if !drive { window.setFrameAutosaveName("main") }
        sea = Sea(core)
        sea.dragging = { [weak self] on in self?.empty?.alphaValue = on ? 0.25 : 1 }
        root.addSubview(sea)
        root.arrange = { [weak self] in self?.arrange() }
        root.changed = { [weak self] in self?.repaint() }
        pickTheme()
        NSWorkspace.shared.notificationCenter.addObserver(self, selector: #selector(woke), name: NSWorkspace.didWakeNotification, object: nil)
        // another Wi-Fi: everything is looked for again at once
        network.pathUpdateHandler = { [weak self] _ in DispatchQueue.main.async { self?.woke() } }
        network.start(queue: .global())
        // the other devices must find it while the window is behind the others as well
        activity = ProcessInfo.processInfo.beginActivity(options: [.userInitiatedAllowingIdleSystemSleep], reason: "Files can arrive")
        window.makeKeyAndOrderFront(nil)
        NSApp.activate(ignoringOtherApps: true)
        sea.run(true)
        if Bundle.main.bundleIdentifier != nil { UNUserNotificationCenter.current().delegate = self }
        for p in waiting { core.send(["do": "add", "paths": p]) }
        waiting = []
        if drive { listen() }
    }
    func application(_ a: NSApplication, openFiles f: [String]) { if core == nil { waiting.append(f) } else { core.send(["do": "add", "paths": f]); window.makeKeyAndOrderFront(nil) }; a.reply(toOpenOrPrint: .success) }
    func applicationShouldHandleReopen(_ a: NSApplication, hasVisibleWindows v: Bool) -> Bool { if !v { window.makeKeyAndOrderFront(nil) }; return true }
    func applicationShouldTerminateAfterLastWindowClosed(_ a: NSApplication) -> Bool { return true }
    func applicationSupportsSecureRestorableState(_ a: NSApplication) -> Bool { return true }
    func applicationWillTerminate(_ n: Notification) { core?.stop() }
    func applicationDidBecomeActive(_ n: Notification) { core?.send(["do": "visible", "on": true]) }
    func applicationDidResignActive(_ n: Notification) { core?.send(["do": "visible", "on": false]) }
    func windowDidChangeOcclusionState(_ n: Notification) { sea.run(window.occlusionState.contains(.visible) || drive) }
    @objc private func woke() { core?.send(["do": "wake"]) }
    private func busy() -> Bool {
        if state.int("busy") == 0 || drive { return false }
        let a = NSAlert()
        a.messageText = L("Files are still travelling", "Ci sono file ancora in viaggio")
        a.informativeText = L("If you close Vault Drop now, the transfers stop.", "Se chiudi Vault Drop adesso, i trasferimenti si interrompono.")
        a.addButton(withTitle: L("Keep it open", "Lascia aperto"))
        a.addButton(withTitle: L("Close", "Chiudi"))
        return a.runModal() == .alertFirstButtonReturn
    }
    private var sure = false
    func windowShouldClose(_ w: NSWindow) -> Bool { sure = !busy(); return sure }
    func applicationShouldTerminate(_ a: NSApplication) -> NSApplication.TerminateReply { return sure || !busy() ? .terminateNow : .terminateCancel }

    // ------------------------------------------------------------------------------ what the core says

    private func hear(_ e: Json) {
        switch e.text("ev") {
        case "state": state = e; show()
        case "toast": toast(e.text("text"), e.flag("bad"))
        case "sound":
            let k = e.text("kind")
            if sounds[k] == nil { sounds[k] = sound(k) }
            sounds[k]?.stop()
            sounds[k]?.play()
        case "notify": notify(e.text("title"), e.text("body"))
        case "allowNotify": if Bundle.main.bundleIdentifier != nil { UNUserNotificationCenter.current().requestAuthorization(options: [.alert, .sound]) { _, _ in } }
        case "pick": pick(e.text("what"), e.text("to"), e.text("mode"))
        case "open": if !drive { NSWorkspace.shared.open(URL(fileURLWithPath: e.text("path"))) }
        case "reveal": if !drive { NSWorkspace.shared.activateFileViewerSelecting([URL(fileURLWithPath: e.text("path"))]) }
        case "url": if let u = URL(string: e.text("url")), ["http", "https"].contains(u.scheme?.lowercased() ?? ""), !drive { NSWorkspace.shared.open(u) }
        case "copy": NSPasteboard.general.clearContents(); NSPasteboard.general.setString(e.text("text"), forType: .string)
        case "trayEmpty": trayPassword?.empty()
        case "wave": wave()
        default: break
        }
    }
    private func notify(_ title: String, _ body: String) {
        guard Bundle.main.bundleIdentifier != nil else { return }
        NSApp.requestUserAttention(.informationalRequest)
        let c = UNUserNotificationCenter.current()
        c.requestAuthorization(options: [.alert, .sound]) { ok, _ in
            guard ok else { return }
            let n = UNMutableNotificationContent()
            n.title = title
            n.body = body
            c.add(UNNotificationRequest(identifier: UUID().uuidString, content: n, trigger: nil))
        }
    }
    private func wave() {
        guard let l = window.contentView, !NSWorkspace.shared.accessibilityDisplayShouldReduceMotion else { NSApp.requestUserAttention(.criticalRequest); return }
        l.wantsLayer = true
        let a = CAKeyframeAnimation(keyPath: "transform.translation.x")
        a.values = [0, -9, 8, -6, 4, 0]
        a.duration = 0.7
        l.layer?.add(a, forKey: "wave")
        NSApp.requestUserAttention(.informationalRequest)
    }
    private func pick(_ what: String, _ to: String, _ mode: String) {
        if drive { return }
        let p = NSOpenPanel(), many = what == "files"
        p.canChooseFiles = many || what == "privateKey" || what == "publicKey"
        p.canChooseDirectories = !p.canChooseFiles
        p.allowsMultipleSelection = many || what == "folder"
        p.canCreateDirectories = what == "destination" || what == "home"
        if what == "destination" || what == "home" { p.prompt = L("Choose", "Scegli") }
        p.beginSheetModal(for: window) { [weak self] r in
            guard let me = self, r == .OK, let first = p.urls.first else { return }
            switch what {
            case "files", "folder": me.core.send(["do": "add", "paths": p.urls.map { $0.path }, "to": to, "mode": mode])
            case "destination": me.core.send(["do": "destination", "to": to, "path": first.path])
            case "home": me.core.send(["do": "home", "path": first.path])
            default: me.core.send(["do": "key", "what": what, "to": to, "path": first.path])
            }
        }
    }

    // --------------------------------------------------------------------------------- what is shown

    private func pickTheme() {
        let t = state.text("theme"), system = UserDefaults.standard.string(forKey: "AppleInterfaceStyle") == "Dark", dark = t == "dark" || (t != "light" && system)
        window.appearance = t == "dark" || t == "light" ? NSAppearance(named: dark ? .darkAqua : .aqua) : nil
        theme = dark ? .night : .light
        window.backgroundColor = theme.bg
    }
    /** Everything is made again with the new colours or words. */
    private func repaint() {
        if state.isEmpty { return }
        pickTheme()
        shapes = [:]
        sheetShape = ""
        cardViews.values.forEach { $0.removeFromSuperview() }
        cardViews = [:]
        panel?.removeFromSuperview()
        panel = nil
        show()
    }
    /** True when this part of the state is different from the last time. */
    private func new(_ name: String, _ v: Any?) -> Bool { let s = shape(v ?? NSNull()); if shapes[name] == s { return false }; shapes[name] = s; return true }

    private func show() {
        let words = state.part("words") ?? [:]
        func w(_ k: String) -> String { return words.text(k) }
        if new("look", [state.text("theme"), state.text("lang")]) {
            language = state.text("lang")
            makeMenu()
            shapes = ["look": shapes["look"] ?? ""]
            sheetShape = ""
            pickTheme()
            (top + [dock, hint, empty, tray, panel, room].compactMap { $0 }).forEach { $0.removeFromSuperview() }
            cardViews.values.forEach { $0.removeFromSuperview() }
            cardViews = [:]
            panel = nil; tray = nil; empty = nil; room = nil
            let l = Led(), s = Label("", 13, .medium, theme.muted, lines: 1), h = Label("", 13, .regular, theme.muted, lines: 1, center: true)
            led = l; status = s; hint = h
            let go = Button("top.connect", w("connect"), icon: "qrcode", .primary) { [weak self] in self?.core.send(["do": "connect"]) }
            let me = Button("top.settings", "", icon: "gear", .outline) { [weak self] in self?.core.send(["do": "settings"]) }
            me.toolTip = w("settings")
            me.setAccessibilityLabel(w("settings"))
            top = [l, s, go, me]
            let d = Row([Button("dock.files", w("files"), icon: "file", .dock) { [weak self] in self?.pick("files", "", "") },
                         Button("dock.folder", w("folder"), icon: "folder-open", .dock) { [weak self] in self?.pick("folder", "", "") },
                         Button("dock.text", w("text"), icon: "message", .dock) { [weak self] in self?.core.send(["do": "text", "text": ""]) }])
            dock = d
            (top + [h, d]).forEach { root.addSubview($0, positioned: .above, relativeTo: sea) }
            sea.needsDisplay = true
        }
        let st = state.part("status") ?? [:]
        led?.good = st.text("led") == "ok"
        if status?.stringValue != st.text("text") { status?.set(st.text("text")); root.needsLayout = true }
        hint?.set(state.text("hint"))
        if new("room", state.text("room")) {
            room?.removeFromSuperview()
            room = nil
            if !state.text("room").isEmpty {
                let r = Row([Label(w("code"), 12.5, .regular, theme.muted, lines: 1), Label(state.text("room"), 12.5, .bold, theme.muted, lines: 1, mono: true), Button("room.leave", w("leave"), .link) { [weak self] in self?.core.send(["do": "leave"]) }], gap: 6)
                room = r
                root.addSubview(r, positioned: .above, relativeTo: sea)
            }
        }
        if new("empty", state["empty"]) {
            empty?.removeFromSuperview()
            empty = nil
            if let e = state.part("empty") {
                let c = Column(10, [Label(e.text("title"), 26, .bold, lines: 0, center: true), Label(e.text("text"), 14, .regular, theme.muted, center: true)])
                let b = Row([Button("empty.connect", w("qr"), icon: "qrcode", .outline) { [weak self] in self?.core.send(["do": "connect"]) }])
                c.add(Middle(b))
                if !e.text("far").isEmpty { c.add(Box(Label(e.text("far"), 13, .regular, theme.text, center: true), pad: 14, side: 16, fill: theme.accentSoft)) }
                empty = c
                root.addSubview(c, positioned: .above, relativeTo: sea)
            }
        }
        showTray(w)
        showCards(w)
        showSheet(w)
        if state.flag("awake") != (asleep != nil) {
            if let a = asleep { ProcessInfo.processInfo.endActivity(a); asleep = nil } else { asleep = ProcessInfo.processInfo.beginActivity(options: [.userInitiated, .idleSystemSleepDisabled], reason: "Files are travelling") }
        }
        root.needsLayout = true
    }

    private func showTray(_ w: (String) -> String) {
        guard let t = state.part("tray") else { tray?.removeFromSuperview(); tray = nil; trayPassword = nil; shapes["tray"] = nil; return }
        if !new("tray", t) { return }
        let had = trayPassword?.value ?? "", writing = trayPassword.map { f in (window.firstResponder as? NSView).map { $0.isDescendant(of: f) } ?? false } ?? false
        tray?.removeFromSuperview()
        trayPassword = nil
        let c = Column(12), mode = t.text("mode")
        c.add(Line(nil, Column(2, [Label(t.text("title"), 14, .semibold, lines: 1), Label(t.text("sub"), 12, .regular, theme.muted, lines: 1)]),
                   Row([Button("tray.add", w("add"), icon: "plus", .icon) { [weak self] in self?.pick("files", "", "") }, Button("tray.empty", w("empty"), icon: "xmark", .icon) { [weak self] in self?.core.send(["do": "emptyTray"]) }], gap: 2)))
        let modes = (t["modes"] as? [[String]] ?? []).map { m -> Button in
            let b = Button("tray.mode.\(m[0])", m[1], .mode) { [weak self] in self?.core.send(["do": "mode", "value": m[0]]) }
            b.on = m[0] == mode
            b.setAccessibilityValue(NSNumber(value: b.on))
            return b
        }
        c.add(Box(Row(modes, gap: 4, equal: true), pad: 4, radius: 9, fill: theme.soft, line: theme.border))
        c.add(Label(t.text("why"), 12, .regular, t.flag("bad") ? theme.bad : theme.muted))
        if t.flag("password") {
            let f = Field("tray.password", had, w("password"), label: w("password"), secret: true, show: w("show"), change: { [weak self] in self?.core.send(["do": "trayPassword", "value": $0]) }, done: {})
            f.wrong = t.flag("passwordBad")
            trayPassword = f
            c.add(f)
            if writing || f.wrong { DispatchQueue.main.async { [weak self] in self?.window.makeFirstResponder(f.input); f.input.currentEditor()?.moveToEndOfDocument(nil) } }
        }
        if t.flag("photos") { c.add(Line(nil, Label(w("clean"), 12.5, .medium), Switch("tray.clean", t.flag("clean"), w("clean")) { [weak self] in self?.core.send(["do": "clean", "on": $0]) })) }
        if t.flag("all") { c.add(Button("tray.all", w("all"), icon: "users", .outline) { [weak self] in self?.core.send(["do": "everyone"]) }) }
        let b = Box(c, pad: 14, radius: 14, fill: theme.panel, line: theme.strong)
        b.shadow = soft()
        tray = b
        root.addSubview(b, positioned: .above, relativeTo: sea)
    }
    private func soft() -> NSShadow { let s = NSShadow(); s.shadowColor = NSColor.black.withAlphaComponent(theme.dark ? 0.5 : 0.16); s.shadowBlurRadius = 24; s.shadowOffset = NSSize(width: 0, height: -6); return s }

    private func showCards(_ w: (String) -> String) {
        let list = state.list("cards")
        if list.isEmpty { panel?.removeFromSuperview(); panel = nil; cardViews = [:]; return }
        if panel == nil {
            let p = Panel()
            panel = p
            cards = Column(0)
            cardViews = [:]
            let s = Scroll(cards, pad: 18, head: 0), t = Label(w("transfers"), 15, .semibold, lines: 1), c = Button("cards.clear", w("clear"), .link) { [weak self] in self?.core.send(["do": "clearFinished"]) }
            scroll = s; panelTitle = t; panelClear = c
            [s, t, c].forEach { p.addSubview($0) }
            root.addSubview(p, positioned: .above, relativeTo: sea)
        }
        var all: [Sized] = [], now: [Int: CardView] = [:]
        for c in list {
            let id = c.int("id")
            let v = cardViews[id] ?? CardView(id) { [weak self] act, more in self?.core.send(["do": "card", "id": id, "act": act].merging(more) { $1 }) }
            v.show(c, window)
            now[id] = v
            all.append(v)
        }
        for (id, v) in cardViews where now[id] == nil { v.removeFromSuperview() }
        cardViews = now
        for v in all where v.superview !== cards { cards.addSubview(v) }
        cards.items = all
        cards.needsLayout = true
        scroll?.arrange()
    }

    private func showSheet(_ w: (String) -> String) {
        guard let s = state.part("sheet") else {
            if shade != nil { shade?.removeFromSuperview(); shade = nil; sheet = nil; sheetShape = ""; values = [:]; window.makeFirstResponder(nil) }
            return
        }
        let id = s.int("id"), name = s.text("name"), now = "\(id)/\(s.int("version"))/\(name == "settings" ? "" : shape(s["parts"] ?? 0))"
        if now == sheetShape { return }
        sheetShape = now
        shade?.removeFromSuperview()
        values = [:]
        let sh = Shade(), card = Card()
        sh.out = { [weak self] in self?.closeSheet() }
        let act: (String, Json) -> Void = { [weak self] a, more in
            guard let me = self else { return }
            var v: Json = [:]
            for (k, f) in me.values { v[k] = f() }
            me.core.send(["do": "sheet", "id": id, "act": a, "values": v].merging(more) { $1 })
        }
        let parts = s.list("parts"), live = name == "settings", submit = (parts.last { $0.text("k") == "buttons" })?.list("items").last { $0.text("tone") == "primary" }?.text("id")
        let body = Column(16)
        var first: NSView?, left: Column?
        if name == "connect" { left = Column(12) }
        var qr: Qr?
        for p in parts {
            guard let v = part(p, live: live, act: act, submit: { if let b = submit { act(b, [:]) } }, first: &first) else { continue }
            if let q = v as? Qr { qr = q; continue }
            if let l = left, let q = qr, l.items.count < 3 {  // beside the QR code: what to do, and the code
                l.add(v)
                if l.items.count == 3 { body.add(Line(q, l, gap: 24)) }
                continue
            }
            body.add(v, after: p.text("k") == "title" ? 6 : nil)
        }
        let t = Label(s.text("title"), 19, .bold, lines: 2), x = Button("sheet.close", w("close"), icon: "xmark", .icon) { [weak self] in self?.closeSheet() }
        let sc = Scroll(body, pad: 22)
        sheetScroll = sc; sheetTitle = t; sheetClose = x
        [t, x, sc].forEach { card.addSubview($0) }
        card.shadow = soft()
        card.setAccessibilityElement(true)
        card.setAccessibilityRole(.group)
        card.setAccessibilityLabel(s.text("title"))
        sh.addSubview(card)
        shade = sh; sheet = card
        root.addSubview(sh)
        arrange()
        if let f = first, !live { window.makeFirstResponder(f) } else { window.makeFirstResponder(x) }
    }
    private func closeSheet() { if let s = state.part("sheet") { core.send(["do": "sheet", "id": s.int("id"), "act": "close"]) } }

    private func part(_ p: Json, live: Bool, act: @escaping (String, Json) -> Void, submit: @escaping () -> Void, first: inout NSView?) -> Sized? {
        let id = p.text("id"), label = p.text("label")
        func button(_ b: Json, _ look: Button.Look) -> Button {
            let i = b.text("id")
            return Button("sheet." + i, b.text("label"), icon: b.text("icon"), b.text("tone") == "primary" ? .primary : b.text("tone") == "bad" ? .bad : look) { act(i, [:]) }
        }
        switch p.text("k") {
        case "text":
            let tone = p.text("tone"), c = tone == "hint" ? theme.muted : tone == "good" ? theme.ok : tone == "bad" ? theme.bad : theme.text
            let l = Label(p.text("v"), tone == "hint" ? 12.5 : 14, tone == "good" ? .semibold : .regular, c)
            l.isSelectable = tone == "hint" && live
            return p.text("icon").isEmpty ? l : Line(Mark(p.text("icon"), c), l, gap: 8)
        case "title": return Label(p.text("v"), 14, .semibold)
        case "quote": return Box(Label(p.text("v"), 14), pad: 10, side: 14, fill: theme.soft)
        case "digits": let l = Label(p.text("v"), 46, .bold, center: true, mono: true); l.setAccessibilityLabel(p.text("v").map { String($0) }.joined(separator: " ")); return l
        case "code": return Column(4, [Label(p.text("label"), 12.5, .regular, theme.muted), Label(p.text("v"), 25, .bold, lines: 1, mono: true)])
        case "qr": return Qr(p.int("size"), p.text("cells"), label)
        case "file": return Line(Sign(p.text("icon"), hex(p.text("color")), 58), Column(3, [Label(p.text("title"), 16, .semibold, lines: 3), Label(p.text("sub"), 12.5, .regular, theme.muted)]), gap: 16)
        case "names": return names(p["items"] as? [[String]] ?? [])
        case "buttons": return Row(p.list("items").map { button($0, .outline) }, gap: 10, right: !live && p.list("items").contains { $0.text("tone") != "" })
        case "grid": return Grid(p.list("items").map { button($0, .card) }, 2)
        case "field":
            if p.flag("area") { let a = Area("sheet." + id, p.text("v"), label: label); values[id] = { [weak a] in a?.view.string ?? "" }; first = first ?? a.view; return Column(7, [Label(label, 13, .semibold), a]) }
            let f = Field("sheet." + id, p.text("v"), p.text("ph"), label: label, max: max(1, p.int("max")), change: { if live { act(id, ["value": $0]) } }, done: submit)
            values[id] = { [weak f] in f?.value ?? "" }
            if first == nil { first = f.input }
            return Column(7, [Label(label, 13, .semibold), f])
        case "select":
            let c = Choice("sheet." + id, p["options"] as? [[String]] ?? [], p.text("v"), label) { if p.flag("live") { act(id, ["value": $0]) } }
            values[id] = { [weak c] in c?.value ?? "" }
            return Line(nil, Label(label, 13, .semibold), c)
        case "toggle":
            let words = Column(1, [Label(label, 14, .medium), Label(p.text("hint"), 12, .regular, theme.muted)])
            return Line(Mark(p.text("icon"), theme.muted, 16), words, Switch("sheet." + id, p.flag("on"), label) { act(id, ["on": $0]) })
        case "colors": return Column(7, [Label(label, 13, .semibold), Colours(p["colors"] as? [String] ?? [], p.int("v"), label) { act(id, ["value": $0]) }])
        case "line": return Line(nil, Label(p.text("v"), 14, lines: 1), Button("sheet." + id, label, .link) { act(id, [:]) })
        default: return nil
        }
    }

    private func toast(_ text: String, _ bad: Bool) {
        let b = Box(Label(text, 13, .medium, bad ? .white : theme.bg, lines: 3), pad: 10, side: 16, fill: bad ? hex("#c2352f") : theme.text)
        b.shadow = soft()
        b.setAccessibilityElement(true)
        b.setAccessibilityLabel(text)
        toasts.append(b)
        if toasts.count > 3 { toasts.removeFirst().removeFromSuperview() }
        root.addSubview(b)
        arrange()
        NSAccessibility.post(element: window as Any, notification: .announcementRequested, userInfo: [.announcement: text, .priority: NSAccessibilityPriorityLevel.high.rawValue])
        DispatchQueue.main.asyncAfter(deadline: .now() + min(8, 3 + Double(text.count) / 30)) { [weak self] in
            b.removeFromSuperview()
            self?.toasts.removeAll { $0 === b }
            self?.arrange()
        }
    }

    // ---------------------------------------------------------------------------------- where things go

    private func arrange() {
        let W = root.bounds.width, H = root.bounds.height
        if W < 10 || sea == nil { return }
        let side: CGFloat = panel == nil ? 0 : min(360, max(280, W * 0.36)), w = W - side
        sea.frame = CGRect(x: 0, y: 0, width: w, height: H)
        if let p = panel {
            p.frame = CGRect(x: w, y: 0, width: side, height: H)
            p.needsDisplay = true
            let k = panelClear?.wide ?? 0
            panelTitle?.frame = CGRect(x: 18, y: 14, width: side - 46 - k, height: 22)
            panelClear?.frame = CGRect(x: side - 16 - k, y: 14, width: k, height: 22)
            scroll?.frame = CGRect(x: 1, y: 40, width: side - 1, height: H - 40)
            scroll?.arrange()
        }
        if top.count == 4, let go = top[2] as? Button {
            top[3].frame = CGRect(x: w - 18 - 38, y: 12, width: 38, height: 36)
            go.frame = CGRect(x: w - 18 - 38 - 8 - go.wide, y: 12, width: go.wide, height: 36)
            led?.frame = CGRect(x: 20, y: 26, width: 9, height: 9)
            status?.frame = CGRect(x: 37, y: 21, width: max(40, go.frame.minX - 47), height: 19)
        }
        room?.frame = CGRect(x: 20, y: 46, width: min(260, w - 40), height: room?.fit(260) ?? 0)
        hint?.frame = CGRect(x: 20, y: room == nil ? 58 : 74, width: w - 40, height: 20)
        let below = dock?.fit(w - 40) ?? 0
        dock?.frame = CGRect(x: 20, y: H - below - 18, width: w - 40, height: below)
        sea.bottom = below + 36
        if let t = tray {
            let k = min(360, w - 40), h = t.fit(k)
            t.frame = CGRect(x: 20, y: H - below - 28 - h, width: k, height: h)
            if w < 860 { sea.bottom = min(H * 0.26, below + 36 + h) }  // the bubbles move up when there is no room beside it
        }
        if let e = empty { let k = min(430, w - 40), h = e.fit(k); e.frame = CGRect(x: (w - k) / 2, y: max(84, H * 0.38 - h / 2), width: k, height: h) }
        if let s = shade, let c = sheet, let t = sheetTitle, let x = sheetClose, let b = sheetScroll {
            s.frame = root.bounds
            let k = min(state.part("sheet")?.text("name") == "connect" ? 620 : 470, W - 24), head = max(34, t.fit(k - 90)) + 18
            c.frame.size = CGSize(width: k, height: 100)
            b.frame = CGRect(x: 1, y: head, width: k - 2, height: 100)
            b.arrange()
            let h = min(H - 24, head + ((b.documentView?.subviews.first as? Sized)?.fit(k - 46) ?? 0) + 44)
            c.frame = CGRect(x: (W - k) / 2, y: max(12, (H - h) / 2), width: k, height: h)
            t.frame = CGRect(x: 22, y: 18 + (head - 18 - t.fit(k - 90)) / 2, width: k - 90, height: t.fit(k - 90))
            x.frame = CGRect(x: k - 50, y: 18 + (head - 18 - 32) / 2, width: 32, height: 32)
            b.frame = CGRect(x: 1, y: head, width: k - 2, height: h - head - 1)
            b.arrange()
        }
        var y = H - 24
        for b in toasts.reversed() { let k = min(b.wide, W - 40, 560), h = b.fit(k); y -= h; b.frame = CGRect(x: (W - k) / 2, y: y, width: k, height: h); y -= 8 }
    }

    // ------------------------------------------------------------------------------------------- menu

    private func makeMenu() {
        let bar = NSMenu()
        func menu(_ title: String, _ items: [NSMenuItem]) { let i = NSMenuItem(), m = NSMenu(title: title); items.forEach { m.addItem($0) }; i.submenu = m; bar.addItem(i) }
        func item(_ t: String, _ s: Selector?, _ k: String = "", _ mask: NSEvent.ModifierFlags = .command, target: AnyObject? = nil) -> NSMenuItem { let i = NSMenuItem(title: t, action: s, keyEquivalent: k); i.keyEquivalentModifierMask = mask; i.target = target; return i }
        menu("Vault Drop", [item(L("About Vault Drop", "Informazioni su Vault Drop"), #selector(about), target: self), .separator(), item(L("Settings…", "Impostazioni…"), #selector(openSettings), ",", target: self), .separator(),
                            item(L("Hide Vault Drop", "Nascondi Vault Drop"), #selector(NSApplication.hide(_:)), "h"), item(L("Hide Others", "Nascondi altre"), #selector(NSApplication.hideOtherApplications(_:)), "h", [.command, .option]),
                            .separator(), item(L("Quit Vault Drop", "Esci da Vault Drop"), #selector(NSApplication.terminate(_:)), "q")])
        menu("File", [item(L("Add files…", "Aggiungi file…"), #selector(addFiles), "o", target: self), item(L("Add a folder…", "Aggiungi una cartella…"), #selector(addFolder), "o", [.command, .shift], target: self),
                      item(L("Send text…", "Invia un testo…"), #selector(sendText), "t", target: self), .separator(), item(L("Connect a device…", "Collega un dispositivo…"), #selector(openConnect), "k", target: self), .separator(),
                      item(L("Close", "Chiudi"), #selector(NSWindow.performClose(_:)), "w")])
        menu(L("Edit", "Modifica"), [item(L("Undo", "Annulla"), Selector(("undo:")), "z"), item(L("Redo", "Ripeti"), Selector(("redo:")), "z", [.command, .shift]), .separator(), item(L("Cut", "Taglia"), #selector(NSText.cut(_:)), "x"),
                                     item(L("Copy", "Copia"), #selector(NSText.copy(_:)), "c"), item(L("Paste", "Incolla"), #selector(NSText.paste(_:)), "v"), item(L("Select All", "Seleziona tutto"), #selector(NSText.selectAll(_:)), "a")])
        menu(L("Window", "Finestra"), [item(L("Minimize", "Contrai"), #selector(NSWindow.performMiniaturize(_:)), "m"), item(L("Zoom", "Ridimensiona"), #selector(NSWindow.performZoom(_:)))])
        menu(L("Help", "Aiuto"), [item(L("Guide", "Guida"), #selector(guide), target: self), item(L("Privacy", "Privacy"), #selector(privacy), target: self)])
        NSApp.mainMenu = bar
    }
    /** Files or words copied elsewhere, pasted while nothing is being written. */
    @objc func paste(_ s: Any?) {
        let b = NSPasteboard.general
        if sea.add(b) { return }
        if let t = b.string(forType: .string), !t.isEmpty { core.send(["do": "text", "text": t]) }
    }
    func validateMenuItem(_ i: NSMenuItem) -> Bool { return state.part("sheet") == nil || ![#selector(addFiles), #selector(addFolder), #selector(sendText), #selector(openConnect), #selector(openSettings), #selector(paste(_:))].contains(i.action) }
    @objc private func addFiles() { pick("files", "", "") }
    @objc private func addFolder() { pick("folder", "", "") }
    @objc private func sendText() { core.send(["do": "text", "text": ""]) }
    @objc private func openConnect() { core.send(["do": "connect"]) }
    @objc private func openSettings() { core.send(["do": "settings"]) }
    @objc private func guide() { NSWorkspace.shared.open(URL(string: "https://documentation.vaultsemplice.com/?guide=drop")!) }
    @objc private func privacy() { NSWorkspace.shared.open(URL(string: "https://drop.vaultsemplice.com/privacy/")!) }
    @objc private func about() {
        let words = L("Files straight from one device to another on the same Wi-Fi.\nLicence: PolyForm Noncommercial 1.0.0. The other software used is listed in the file LICENSES inside the app.",
                      "File direttamente da un dispositivo all’altro sullo stesso Wi-Fi.\nLicenza: PolyForm Noncommercial 1.0.0. Gli altri software usati sono elencati nel file LICENSES dentro l’app.")
        NSApp.orderFrontStandardAboutPanel(options: [.credits: NSAttributedString(string: words, attributes: [.font: NSFont.systemFont(ofSize: 11), .foregroundColor: NSColor.labelColor])])
    }
    func userNotificationCenter(_ c: UNUserNotificationCenter, didReceive r: UNNotificationResponse, withCompletionHandler done: @escaping () -> Void) { DispatchQueue.main.async { NSApp.activate(ignoringOtherApps: true); self.window.makeKeyAndOrderFront(nil) }; done() }
    @objc func cancelOperation(_ s: Any?) { if shade != nil { closeSheet() } else if tray != nil { core.send(["do": "emptyTray"]) } }

    // ------------------------------------------------------------------------- for the automatic tests

    /** With --drive the app reads commands from the standard input, one JSON per line, and prints every event:
     *  press a button, write in a field, take a picture of its own window. Nothing else can use it. */
    private func listen() {
        core.echo = { print($0); fflush(stdout) }
        core.send(["do": "resend"])
        DispatchQueue.global().async {
            while let l = readLine() {
                DispatchQueue.main.async { self.driven(l) }
            }
            DispatchQueue.main.async { NSApp.terminate(nil) }
        }
    }
    private func find(_ id: String, _ v: NSView) -> NSView? {
        if v.identifier?.rawValue == id && !v.isHidden { return v }
        for s in v.subviews.reversed() { if let f = find(id, s) { return f } }
        return nil
    }
    private func driven(_ line: String) {
        guard let m = (try? JSONSerialization.jsonObject(with: Data(line.utf8))) as? Json else { return }
        func said(_ j: Json) { if let d = try? JSONSerialization.data(withJSONObject: j) { print(String(data: d, encoding: .utf8)!); fflush(stdout) } }
        if let id = m["press"] as? String {
            let v = find(id, root) as? NSControl
            (v as? NSButton)?.performClick(nil)
            said(["ev": "pressed", "id": id, "ok": v != nil])
        } else if m["tap"] != nil {  // the first bubble of another device, looked for where the picture shows it
            var who = ""
            for y in stride(from: 20, to: sea.bounds.height, by: 12) where who.isEmpty { for x in stride(from: 10, to: sea.bounds.width, by: 12) { let id = core.at(CGPoint(x: x, y: y)); if !id.isEmpty && id != "me" { who = id; break } } }
            if !who.isEmpty { core.send(["do": "tap", "id": who]) }
            said(["ev": "tapped", "ok": !who.isEmpty])
        } else if let id = m["write"] as? String {
            let v = find(id, root)
            window.makeFirstResponder(v)
            if let t = (v as? NSTextView) ?? ((v as? NSTextField)?.currentEditor() as? NSTextView) { t.selectAll(nil); t.insertText(m.text("value"), replacementRange: t.selectedRange()) }
            said(["ev": "written", "id": id, "ok": v != nil])
        } else if let path = m["shot"] as? String {
            arrange()
            root.layoutSubtreeIfNeeded()
            if let b = root.bitmapImageRepForCachingDisplay(in: root.bounds) { root.cacheDisplay(in: root.bounds, to: b); try? b.representation(using: .png, properties: [:])?.write(to: URL(fileURLWithPath: path)) }
            said(["ev": "shot", "path": path])
        } else if let s = m["size"] as? [Double] { window.setContentSize(NSSize(width: s[0], height: s[1])); said(["ev": "sized"]) }
        else if let h = m["hold"] as? [Double] { core.hold(h[2] > 0, CGPoint(x: h[0], y: h[1]), Int(h[2])) }
        else { core.send(line) }
    }
}

/** Keeps a row in the middle. */
final class Middle: Flipped, Sized {
    private let inside: Row
    init(_ r: Row) { inside = r; super.init(frame: .zero); addSubview(r) }
    required init?(coder: NSCoder) { fatalError() }
    private func used(_ w: CGFloat) -> CGFloat { return min(w, inside.wide) }
    func fit(_ width: CGFloat) -> CGFloat { return inside.fit(width) + 10 }
    override func layout() { super.layout(); let k = used(bounds.width); inside.frame = CGRect(x: (bounds.width - k) / 2, y: 10, width: k, height: bounds.height - 10) }
}
/** Names and sizes, one per line. */
func names(_ list: [[String]]) -> Sized {
    return Column(7, list.map { Line(nil, Label($0.first ?? "", 12.5, lines: 1), Label($0.last ?? "", 12, .regular, theme.muted, lines: 1)) })
}

/** One transfer, or one text, in the list on the right. */
final class CardView: Flipped, Sized {
    private var body = Column(10), bar: Bar?, info: Label?, old = "", open = false, password: Field?
    private let act: (String, Json) -> Void, id: Int
    init(_ id: Int, _ act: @escaping (String, Json) -> Void) { self.id = id; self.act = act; super.init(frame: .zero) }
    required init?(coder: NSCoder) { fatalError() }
    func fit(_ width: CGFloat) -> CGFloat { return body.fit(width) + 29 }
    override func layout() { super.layout(); body.frame = CGRect(x: 0, y: 14, width: bounds.width, height: bounds.height - 29) }
    override func draw(_ r: NSRect) { theme.border.setFill(); CGRect(x: 0, y: bounds.height - 1, width: bounds.width, height: 1).fill() }

    func show(_ c: Json, _ window: NSWindow) {
        var still = c
        still["bar"] = c["bar"] is NSNumber
        still["info"] = nil
        let now = shape(still)
        if now != old { old = now; build(c, window) }
        bar?.part = c.number("bar") ?? 0
        if let i = info, i.stringValue != c.text("info") { i.set(c.text("info")); body.needsLayout = true }
    }
    private func build(_ c: Json, _ window: NSWindow) {
        let typed = password?.value ?? "", writing = password.map { f in (window.firstResponder as? NSView).map { $0.isDescendant(of: f) } ?? false } ?? false, key = "card.\(id)."
        body.removeFromSuperview()
        body = Column(10)
        password = nil
        let small = c.list("small").map { b -> Button in
            let i = b.text("id"), v = Button(key + i, b.text("label"), icon: b.text("icon"), .icon) { [act] in act(i, [:]) }
            v.isEnabled = !b.flag("off")
            return v
        }
        var picture: NSImage?
        if !c.text("image").isEmpty, let s = CGImageSourceCreateWithURL(URL(fileURLWithPath: c.text("image")) as CFURL, nil),
           let i = CGImageSourceCreateThumbnailAtIndex(s, 0, [kCGImageSourceCreateThumbnailFromImageAlways: true, kCGImageSourceCreateThumbnailWithTransform: true, kCGImageSourceThumbnailMaxPixelSize: 160] as CFDictionary) { picture = NSImage(cgImage: i, size: .zero) }
        body.add(Line(Sign(c.text("icon"), c.flag("off") ? theme.muted : hex(c.text("color")), 40, image: picture), Column(2, [Label(c.text("title"), 14, .semibold, lines: 1), Label(c.text("sub"), 12.5, .regular, theme.muted, lines: 1)]), small.isEmpty ? nil : Row(small, gap: 0)))
        if c["bar"] is NSNumber { let b = Bar(hex(c.text("color"))); bar = b; body.add(b, after: 8) } else { bar = nil }
        if !c.text("said").isEmpty {
            let l = Label(String(c.text("said").prefix(3000)), 13.5, lines: 9)
            l.isSelectable = true
            body.add(Box(l, pad: 10, fill: theme.soft))
        }
        let i = Label(c.text("info"), 12.5, .regular, c.flag("bad") ? theme.bad : theme.muted, mono: true)
        info = i
        if !c.text("info").isEmpty { body.add(i) }
        if let p = c.part("password") {
            let go: () -> Void = { [weak self] in if let v = self?.password?.value, !v.isEmpty { self?.act("password", ["value": v]) } }
            let f = Field(key + "password", typed, p.text("ph"), label: p.text("ph"), secret: true, show: "", change: { _ in }, done: go)
            f.wrong = !p.text("why").isEmpty
            password = f
            let b = Button(key + "unlock", p.text("label"), .primary, press: go)
            b.isEnabled = !p.flag("busy")
            body.add(Line(nil, f, b, gap: 8))
            if !p.text("why").isEmpty { body.add(Label(p.text("why"), 12.5, .regular, theme.bad)) }
            if writing { DispatchQueue.main.async { window.makeFirstResponder(f.input) } }
        }
        let acts = c.list("acts")
        if !acts.isEmpty { body.add(Row(acts.map { b in let i = b.text("id"); return Button(key + i, b.text("label"), icon: b.text("icon"), b.text("tone") == "primary" ? .primary : .outline) { [act] in act(i, [:]) } })) }
        if let n = c["names"] as? [[String]] {
            let list = names(n)
            list.isHidden = !open
            body.add(Row([Button(key + "names", c.text("namesTitle"), .link) { [weak self] in
                guard let me = self else { return }
                me.open.toggle()
                list.isHidden = !me.open
                (me.enclosingScrollView as? Scroll)?.arrange()
                me.superview?.needsLayout = true
                me.needsLayout = true
                me.body.needsLayout = true
            }]))
            body.add(list)
        }
        addSubview(body)
        needsLayout = true
    }
}

let app = App()
NSApplication.shared.delegate = app
NSApplication.shared.setActivationPolicy(.regular)
NSApplication.shared.run()

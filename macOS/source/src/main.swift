import AppKit
import SwiftUI

final class LightPanel: NSPanel {
  weak var model: Controls?
  override var canBecomeKey: Bool { false }
  override var canBecomeMain: Bool { false }
  override func sendEvent(_ event: NSEvent) {
    if let view = contentView {
      let p = view.convert(event.locationInWindow, from: nil)
      if event.type == .scrollWheel {
        model?.wheel(event, at: p)
        return
      }
      if event.type == .leftMouseDown && p.y < 41 && p.x < 260 {
        performDrag(with: event)
        return
      }
    }
    super.sendEvent(event)
  }
}
class Hosting<Content: View>: NSHostingView<Content> {
  override func acceptsFirstMouse(for event: NSEvent?) -> Bool { true }
}
@_cdecl("onKey")
func handleKey(_ k: Int32) {
  DispatchQueue.main.async { delegate.model.key(Int(k)) }
}
final class AppDelegate: NSObject, NSApplicationDelegate {
  let hub = Hub()
  lazy var model = Controls(hub)
  lazy var api = API(hub)
  let panel = LightPanel(
    contentRect: NSRect(x: 0, y: 0, width: 356, height: 514),
    styleMask: [.borderless, .nonactivatingPanel], backing: .buffered, defer: false)
  let bar = NSStatusBar.system.statusItem(withLength: NSStatusItem.squareLength)
  let keys = NSMenuItem(title: "全局快捷键", action: #selector(toggleKeys), keyEquivalent: "")
  func applicationDidFinishLaunching(_ note: Notification) {
    signal(SIGPIPE, SIG_IGN)
    do { try api.start() } catch {
      let alert = NSAlert()
      alert.messageText = "Square Light 无法启动"
      alert.informativeText = String(describing: error)
      alert.runModal()
      NSApp.terminate(nil)
      return
    }
    model.hide = { [weak self] in self?.hide() }
    model.hotkeys = { [weak self] enabled in self?.setKeys(enabled) }
    panel.title = "Square Light"
    panel.isReleasedWhenClosed = false
    panel.hidesOnDeactivate = false
    panel.isFloatingPanel = true
    panel.isOpaque = false
    panel.backgroundColor = .clear
    panel.hasShadow = true
    panel.level = .floating
    panel.collectionBehavior = [.canJoinAllSpaces, .fullScreenAuxiliary, .ignoresCycle]
    panel.model = model
    panel.contentView = Hosting(rootView: PanelView().environmentObject(model))
    let screen = NSScreen.main?.visibleFrame ?? NSRect(x: 0, y: 0, width: 1200, height: 800)
    panel.setFrameTopLeftPoint(NSPoint(x: screen.maxX - 379, y: screen.maxY - 60))
    panel.setFrameAutosaveName("SquareLightPanel")
    let icon = NSImage(
      systemSymbolName: "bolt.square.fill", accessibilityDescription: "Square Light")
    icon?.isTemplate = true
    bar.button?.image = icon
    bar.button?.toolTip = "Square Light · 闪光灯控制"
    let menu = NSMenu()
    menu.addItem(withTitle: "显示或隐藏控光面板", action: #selector(toggle), keyEquivalent: "").target = self
    keys.target = self
    menu.addItem(keys)
    let hint = menu.addItem(withTitle: "⌃⌥  ↑↓ 调功   ←→ 切组   空格试闪", action: nil, keyEquivalent: "")
    hint.isEnabled = false
    menu.addItem(.separator())
    menu.addItem(withTitle: "退出并释放 USB", action: #selector(quit), keyEquivalent: "").target = self
    bar.menu = menu
    show()
    hub.start()
  }
  func show() {
    panel.orderFrontRegardless()
    setKeys(UserDefaults.standard.bool(forKey: "hotkeys"))
  }
  func hide() {
    panel.orderOut(nil)
    set_keys(0)
  }
  func setKeys(_ value: Bool) {
    model.shortcuts = value
    keys.state = value ? .on : .off
    UserDefaults.standard.set(value, forKey: "hotkeys")
    set_keys(value && panel.isVisible ? 1 : 0)
  }
  @objc func toggleKeys() { setKeys(!model.shortcuts) }
  @objc func toggle() { if panel.isVisible { hide() } else { show() } }
  @objc func quit() { NSApp.terminate(nil) }
  func applicationShouldHandleReopen(_ sender: NSApplication, hasVisibleWindows flag: Bool) -> Bool
  {
    show()
    return true
  }
  func applicationShouldTerminate(_ sender: NSApplication) -> NSApplication.TerminateReply {
    set_keys(0)
    hub.io.async { DispatchQueue.main.async { sender.reply(toApplicationShouldTerminate: true) } }
    return .terminateLater
  }
}
let application = NSApplication.shared
let delegate = AppDelegate()
application.setActivationPolicy(.accessory)
application.delegate = delegate
application.run()

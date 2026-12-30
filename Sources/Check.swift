import SwiftUI
import AVFoundation
@MainActor func check(_ m:Monitor,_ path:String) async {
    func pause() async { try? await Task.sleep(for:.milliseconds(200)) }
    await pause()
    guard let w = NSApp.windows.first(where:{$0.title == "UVC Monitor"}) else { exit(2) }
    precondition(candidate(["A","B"],usb:["B"]) == "B")
    precondition(candidate(["A","B"],usb:["A","B"]).isEmpty)
    precondition(candidate(["A"],usb:["B"]).isEmpty)
    precondition(gain(0.5,muted:true)==0 && gain(0.5,muted:false)==0.5)
    let route = AudioRoute(input:"USB",volume:gain(0.25,muted:false))
    precondition(route.enabled && route.outputID == nil && route.volume == 0.25)
    precondition(!AudioRoute(input:"",volume:0).enabled)
    precondition(available("USB",in:["built-in"]).isEmpty)
    precondition(available("USB",in:["built-in","USB"]) == "USB")
    m.choose(demo)
    precondition(m.prefs.string(forKey:"video") == demo)
    m.start()
    precondition(m.pattern != nil)
    m.failed(Notification(name:AVCaptureSession.runtimeErrorNotification,object:m.pipe!.session))
    await pause()
    precondition(m.status.contains("再開"))
    precondition(m.pipe == nil && m.pattern == nil)
    m.save()
    precondition(m.notice.contains("ありません"))
    m.start()
    m.clean = true
    await pause()
    w.toggleFullScreen(nil)
    for _ in 0..<25 { await pause(); if w.styleMask.contains(.fullScreen) { break } }
    precondition(w.styleMask.contains(.fullScreen))
    await pause()
    let dir = URL(fileURLWithPath:path,isDirectory:true)
    m.save(dir.appendingPathComponent("missing/error.png"))
    for _ in 0..<25 { await pause(); if m.notice.contains("失敗") { break } }
    precondition(m.notice.contains("失敗"))
    m.save(dir.appendingPathComponent("pattern.png"))
    for _ in 0..<25 { await pause(); if m.notice.contains("保存完了") { break } }
    precondition(m.notice.contains("保存完了"))
    w.toggleFullScreen(nil)
    for _ in 0..<25 { await pause(); if !w.styleMask.contains(.fullScreen) { break } }
    precondition(!w.styleMask.contains(.fullScreen))
    m.stop()
    try! "PASS".write(to:dir.appendingPathComponent("result"),atomically:true,encoding:.utf8)
    NSApp.terminate(nil)
}

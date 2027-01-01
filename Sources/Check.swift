import SwiftUI
import AVFoundation
@MainActor func check(_ m:Monitor,_ path:String) async {
    checkDiagnostics()
    requireTest(prefersNative(kCVPixelFormatType_422YpCbCr8_yuvs))
    requireTest(prefersNative(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange))
    requireTest(!prefersNative(kCMVideoCodecType_JPEG))
    requireTest(!prefersNative(kCMVideoCodecType_H264))
    requireTest(!prefersNative(0))
    let area = CGRect(x:0,y:0,width:1600,height:900)
    requireTest(DisplayAspect.original.frame(in:area) == area)
    requireTest(DisplayAspect.standard.frame(in:area) == CGRect(x:200,y:0,width:1200,height:900))
    requireTest(DisplayAspect.wide.frame(in:CGRect(x:0,y:0,width:1600,height:1200)) == CGRect(x:0,y:150,width:1600,height:900))
    func pause() async { try? await Task.sleep(nanoseconds:200_000_000) }
    await pause()
    guard let w = NSApp.windows.first(where:{$0.title == "UVC Monitor"}) else { exit(2) }
    requireTest(candidate(["A","B"],usb:["B"]) == "B")
    requireTest(candidate(["A","B"],usb:["A","B"]).isEmpty)
    requireTest(candidate(["A"],usb:["B"]).isEmpty)
    requireTest(gain(0.5,muted:true)==0 && gain(0.5,muted:false)==0.5)
    let route = AudioRoute(input:"USB",volume:gain(0.25,muted:false))
    requireTest(route.enabled && route.outputID == nil && route.volume == 0.25)
    requireTest(!AudioRoute(input:"",volume:0).enabled)
    requireTest(available("USB",in:["built-in"]).isEmpty)
    requireTest(available("USB",in:["built-in","USB"]) == "USB")
    m.choose(demo)
    requireTest(m.prefs.string(forKey:"video") == demo)
    m.start()
    requireTest(m.pattern != nil)
    if CommandLine.arguments.contains("--movie-check") {
        await checkMovies(m,URL(fileURLWithPath:path,isDirectory:true))
        return
    }
    checkModeRecovery(m)
    m.failed(Notification(name:AVCaptureSession.runtimeErrorNotification,object:m.pipe!.session))
    await pause()
    requireTest(m.status.contains("再開"))
    requireTest(m.pipe == nil && m.pattern == nil)
    m.save()
    requireTest(m.notice.contains("ありません"))
    m.start()
    await rangeChecks(m,URL(fileURLWithPath:path,isDirectory:true))
    m.stop(); await pause(); m.mode = barsName; m.start()
    m.aspect = .wide
    m.clean = true
    await pause()
    let fullscreen = !CommandLine.arguments.contains("--windowed")
    if fullscreen {
        if !w.styleMask.contains(.fullScreen) { w.toggleFullScreen(nil) }
        for _ in 0..<25 { await pause(); if w.styleMask.contains(.fullScreen) { break } }
        requireTest(w.styleMask.contains(.fullScreen))
        await pause()
    }
    m.aspect = .standard
    await pause()
    requireTest(m.prefs.string(forKey:"aspect") == "standard")
    let dir = URL(fileURLWithPath:path,isDirectory:true)
    m.save(dir.appendingPathComponent("missing/error.png"))
    for _ in 0..<25 { await pause(); if m.notice.contains("失敗") { break } }
    requireTest(m.notice.contains("失敗"))
    m.save(dir.appendingPathComponent("pattern.png"))
    for _ in 0..<25 { await pause(); if m.notice.contains("保存完了") { break } }
    requireTest(m.notice.contains("保存完了"))
    if fullscreen {
        w.toggleFullScreen(nil)
        for _ in 0..<25 { await pause(); if !w.styleMask.contains(.fullScreen) { break } }
        requireTest(!w.styleMask.contains(.fullScreen))
    }
    m.stop()
    try! "PASS".write(to:dir.appendingPathComponent("result"),atomically:true,encoding:.utf8)
    NSApp.terminate(nil)
}

func checkDiagnostics() {
    let a = Signal(width:1920,height:1080,code:kCVPixelFormatType_422YpCbCr8_yuvs)
    let b = Signal(width:1280,height:720,code:kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange)
    let t = CMTime(value:1,timescale:60)
    func mock(_ duration:CMTime,_ same:Bool,_ reading:Reading?) -> Diagnostics {
        Diagnostics(active:a,shortest:duration,longest:duration,target:t,sameFormat:same,received:reading)
    }
    let ok = mock(t,true,Reading(signal:a,fps:59.94))
    requireTest(ok.matches && ok.notes.isEmpty && ok.deviceLabel.contains("yuvs"))
    let converted = mock(t,true,Reading(signal:b,fps:30))
    requireTest(converted.matches && converted.received!.label.contains("420v"))
    for note in ["寸法","形式変換","fps"] { requireTest(converted.notes.contains(note)) }
    requireTest(!mock(t,false,nil).matches)
    requireTest(!mock(.invalid,true,nil).verified)
    requireTest(!mock(CMTime(value:1001,timescale:60000),true,nil).matches)
}

func requireTest(_ condition:Bool,file:String = #fileID,line:Int = #line) {
    if !condition, let path = testPath {
        try? "FAIL \(file) line \(line)".write(to:URL(fileURLWithPath:path).appendingPathComponent("result"),atomically:true,encoding:.utf8)
        exit(1)
    }
}

@MainActor func checkModeRecovery(_ monitor:Monitor) {
    let desired = Signal(width:1360,height:768,code:kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange)
    let fallback = Signal(width:1920,height:1080,code:desired.code)
    let slow = CMTime(value:1,timescale:20)
    let fast = CMTime(value:1,timescale:60)
    let output = Signal(width:1920,height:1080,code:kCVPixelFormatType_422YpCbCr8)
    let mismatch = Diagnostics(active:fallback,shortest:slow,longest:slow,target:fast,
                               sameFormat:false,received:Reading(signal:output,fps:19.83))
    let recovered = Diagnostics(active:desired,shortest:fast,longest:fast,target:fast,
                                sameFormat:true,received:Reading(signal:desired,fps:59.98))
    let wrongRate = Diagnostics(active:desired,shortest:slow,longest:slow,target:fast,
                                sameFormat:true,received:nil)
    let pipe = monitor.pipe
    for _ in 0..<30 {
        monitor.receive(mismatch)
        requireTest(monitor.pipe === pipe && monitor.diagnostics?.matches == false)
    }
    monitor.receive(wrongRate)
    requireTest(monitor.pipe === pipe)
    monitor.stalled = true
    monitor.receive(recovered)
    requireTest(monitor.diagnostics?.matches == true && !monitor.stalled)
}

@MainActor func checkMovies(_ m:Monitor,_ dir:URL) async {
    func waitFor(_ condition:()->Bool) async {
        for _ in 0..<150 {
            if condition() {return}
            try? await Task.sleep(nanoseconds:100_000_000)
        }
        print(m.movieInfo)
        requireTest(false)
    }
    await waitFor { !m.probing }
    let target = dir.appendingPathComponent("removable",isDirectory:true)
    try! FileManager.default.createDirectory(at:target,withIntermediateDirectories:false)
    m.useFolder(target)
    await waitFor {m.canRecord}
    let offline = dir.appendingPathComponent("detached")
    try! FileManager.default.moveItem(at:target,to:offline)
    try! FileManager.default.createDirectory(at:target,withIntermediateDirectories:false)
    m.updateSpace()
    await waitFor {m.folderWarning != nil}
    requireTest(!m.canRecord)
    try! FileManager.default.moveItem(at:target,to:dir.appendingPathComponent("replacement"))
    try! FileManager.default.moveItem(at:offline,to:target)
    m.updateSpace()
    await waitFor {m.canRecord}
    m.toggleMovie()
    await waitFor {m.elapsed>=1}
    try! FileManager.default.moveItem(at:target,to:dir.appendingPathComponent("offline"))
    await waitFor {!m.recording && m.folderWarning != nil}
    requireTest(!m.canRecord && m.notice.contains("ディスク"))
    m.resetFolder()
    requireTest(m.folder == FileManager.default.urls(for:.moviesDirectory,in:.userDomainMask)[0])
    m.useFolder(dir)
    await waitFor {m.canRecord}
    m.minutes = -1
    m.customMinutes = "1"
    m.toggleMovie()
    await waitFor { m.elapsed>=1 }
    requireTest(m.limit==60)
    m.extend(900)
    requireTest(m.limit==960)
    m.extend(0)
    requireTest(m.limit==0)
    m.extend(1800)
    requireTest(m.limit>=1801)
    m.save(dir.appendingPathComponent("during.png"))
    m.clean=true
    // Accelerate the same deadline logic for an unattended test.
    m.limit=m.elapsed+2
    await waitFor { !m.recording }
    requireTest(m.movieInfo.contains("指定時間に到達"))
    requireTest(FileManager.default.fileExists(atPath:dir.appendingPathComponent("during.png").path))
    m.minutes=0
    await waitFor {m.canRecord}
    m.toggleMovie()
    await waitFor { m.elapsed>=1 }
    requireTest(m.limit==0)
    m.stop()
    await waitFor { !m.recording }
    requireTest(m.movieInfo.hasPrefix("保存完了"))
    m.start()
    await waitFor {m.canRecord}
    m.toggleMovie()
    await waitFor {m.elapsed>=1}
    _ = Timer.scheduledTimer(withTimeInterval:0.1,repeats:false) { _ in NSApp.terminate(nil) }
}

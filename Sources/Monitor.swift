import SwiftUI
import Metal
@preconcurrency import AVFoundation
import CoreAudio

let testPath = CommandLine.arguments.dropFirst().first == "--self-test" ? CommandLine.arguments.last : nil
let demo = "pattern"
func candidate(_ links:[String], usb:Set<String>) -> String {
    let matches = usb.intersection(links)
    return matches.count == 1 ? matches.first! : ""
}
func available(_ id:String, in ids:[String]) -> String {
    ids.contains(id) ? id : ""
}
struct AudioRoute {
    let input:String
    let outputID:String? = nil // system default
    let volume:Float
    var enabled:Bool { !input.isEmpty }
}
func gain(_ level:Double, muted:Bool) -> Float { muted ? 0 : Float(level) }

@MainActor
final class Monitor: NSObject, ObservableObject {
    let prefs = testPath == nil ? UserDefaults.standard : UserDefaults(suiteName:UUID().uuidString)!
    let worker = DispatchQueue(label:"monitor.session")
    @Published var videos = [AVCaptureDevice]()
    @Published var sounds = [AVCaptureDevice]()
    @Published var modes = [Mode]()
    @Published var video = ""
    @Published var sound = ""
    @Published var mode = ""
    @Published var aspect = DisplayAspect.original {
        didSet { prefs.set(aspect.rawValue,forKey:"aspect") }
    }
    @Published var level = 0.25
    @Published var muted = false
    @Published var status = "入力を選んで開始してください"
    @Published var diagnostics:Diagnostics?
    @Published var pipe:Pipeline?
    @Published var pattern:Bool?
    @Published var range = InputRange.auto {
        didSet { prefs.set(range.rawValue,forKey:"inputRange") }
    }
    var rangeLabel:String { pipe?.frames.snapshot()?.label(range) ?? "—" }
    @Published var notice = ""
    @Published var live = false
    @Published var clean = false
    @Published var movieFormat:MovieFormat?
    @Published var codecs:[MovieCodec:Bool] = [:]
    @Published var codec = MovieCodec.hevc
    @Published var quality = Quality.standard { didSet { prefs.set(quality.rawValue,forKey:"quality") } }
    @Published var folder = FileManager.default.urls(for:.moviesDirectory,in:.userDomainMask)[0]
    @Published var space:Int64?
    @Published var folderChecked = false
    var destinationID = ""
    var folderCheckID = 0
    @Published var minutes = 0
    @Published var customMinutes = "90"
    @Published var limit = 0 { didSet { movie?.setLimit(limit) } }
    @Published var elapsed = 0
    @Published var movieInfo = ""
    @Published var recording = false
    @Published var finalizing = false
    @Published var probing = false
    var movie:Movie?
    var recordingStart:TimeInterval = 0
    var movieTimer:DispatchSourceTimer?
    var demoTimer:DispatchSourceTimer?
    var quitting = false
    var generation = 0
    var lastFrame = Date()
    var selected:AVCaptureDevice? { videos.first { $0.uniqueID == video } }
    var volume:Float { gain(level,muted:muted) }
    override init() {
        super.init()
        quality = Quality(rawValue:prefs.string(forKey:"quality") ?? "") ?? .standard
        if let path = prefs.string(forKey:"movieFolder") {
            folder = URL(fileURLWithPath:path,isDirectory:true)
            destinationID = prefs.string(forKey:"movieDestinationID") ?? ""
        } else { destinationID = (try? MoviePlan.identity(folder)) ?? "" }
        updateSpace()
        range = InputRange(rawValue:prefs.string(forKey:"inputRange") ?? "") ?? .auto
        aspect = DisplayAspect(rawValue:prefs.string(forKey:"aspect") ?? "") ?? .original
        level = prefs.object(forKey:"level") as? Double ?? 0.25
        muted = prefs.bool(forKey:"mute")
        if testPath == nil {
            for name in [AVCaptureDevice.wasConnectedNotification, AVCaptureDevice.wasDisconnectedNotification] {
                NotificationCenter.default.addObserver(self, selector:#selector(changed(_:)),name:name,object:nil)
            }
            refresh()
        }
    }
    @objc nonisolated func changed(_ note:Notification) {
        DispatchQueue.main.async { self.refresh() }
    }
    func refresh() {
        guard testPath == nil else { return }
        let videoTypes:[AVCaptureDevice.DeviceType]
        let audioTypes:[AVCaptureDevice.DeviceType]
        if #available(macOS 14, *) {
            videoTypes = [.external,.builtInWideAngleCamera,.continuityCamera]
            audioTypes = [.microphone,.external]
        } else {
            videoTypes = [.externalUnknown,.builtInWideAngleCamera]
            audioTypes = [.builtInMicrophone,.externalUnknown]
        }
        videos = AVCaptureDevice.DiscoverySession(deviceTypes:videoTypes,mediaType:.video,position:.unspecified).devices
        sounds = AVCaptureDevice.DiscoverySession(deviceTypes:audioTypes,mediaType:.audio,position:.unspecified).devices
        if pipe != nil {
            if video == demo || (selected != nil && (sound.isEmpty || sounds.contains { $0.uniqueID == sound })) { return }
            stop("入力切断 • 再接続後に開始してください")
        }
        let saved = prefs.string(forKey:"video") ?? ""
        choose(available(saved,in:[demo]+videos.map(\.uniqueID)), remember:false)
    }
    func choose(_ id:String, remember:Bool = true) {
        video = id
        if remember { prefs.set(id,forKey:"video") }
        modes = selected.map(Mode.list) ?? []
        mode = modes.first { $0.name == prefs.string(forKey:"mode"+id) }?.name ?? modes.first?.name ?? ""
        if id == demo { mode = prefs.string(forKey:"mode"+id) == rampName ? rampName : barsName }
        sound = ""
        guard let device = selected else { return }
        if let saved = prefs.string(forKey:"audio"+id) {
            if sounds.contains(where:{$0.uniqueID == saved}) { sound = saved }
            else if !saved.isEmpty { status = "前回の音声入力なし • 音声を再選択してください" }
        } else if device.transportType == Int32(kAudioDeviceTransportTypeUSB) {
            sound = candidate(device.linkedDevices.map(\.uniqueID),usb:Set(sounds.filter { $0.transportType == Int32(kAudioDeviceTransportTypeUSB) }.map(\.uniqueID)))
        }
    }
    func adjust() {
        prefs.set(level,forKey:"level")
        prefs.set(muted,forKey:"mute")
        if !sound.isEmpty, let p = pipe {
            let value = volume
            worker.async { p.audio.volume = value }
        }
    }
    func stop(_ message:String = "停止中") {
        endMovie()
        movieFormat = nil
        codecs = [:]
        probing = false
        generation += 1
        if let p = pipe {
            NotificationCenter.default.removeObserver(self,name:nil,object:p.session)
            if pattern == nil { worker.async { p.session.stopRunning() } }
        }
        live = false
        stalled = false
        pipe = nil
        pattern = nil
        diagnostics = nil
        clean = false
        status = message
    }
    @objc nonisolated func failed(_ note:Notification) {
        let session = note.object as? AVCaptureSession
        let reason = (note.userInfo?[AVCaptureSessionErrorKey] as? NSError)?.localizedDescription ?? "入力中断"
        DispatchQueue.main.async { if self.pipe?.session === session { self.stop(reason+" • 再開してください") } }
    }
    func start() {
        guard pipe == nil, !recording else { return }
        guard MTLCreateSystemDefaultDevice() != nil else {status = "Metalを利用できません"; return}
        let p = Pipeline()
        pipe = p
        if video == demo {
            pattern = p.frames.synthetic(ramp:mode == rampName)
            prepareMovie(MovieFormat(width:1920,height:1080,fps:30))
            status = "合成テスト • 1920×1080 • 静止画 / 無音"
            return
        }
        let token = generation
        let a = sounds.first { $0.uniqueID == sound }
        guard testPath == nil, let v = selected, let m = modes.first(where:{$0.name == mode}), sound.isEmpty || a != nil else { stop("入力を再選択してください"); return }
        status = "権限確認・接続中…"
        Task {
            for type:AVMediaType in (a == nil ? [.video] : [.video,.audio]) {
                guard token == generation else { return }
                let ok = await AVCaptureDevice.requestAccess(for:type)
                guard token == generation else { return }
                if !ok { stop("システム設定 → プライバシーとセキュリティ → "+(type == .video ? "カメラ" : "マイク")+" を許可し再開"); return }
            }
            for name in [AVCaptureSession.runtimeErrorNotification, AVCaptureSession.wasInterruptedNotification] {
                NotificationCenter.default.addObserver(self,selector:#selector(failed),name:name,object:p.session)
            }
            let queue = worker
            p.frames.report = { [weak owner = self, weak p = p] info in
                queue.async { [weak p, weak owner] in
                    guard let p, p.session.isRunning else { return }
                    let reading = Diagnostics.read(v,m,info)
                    DispatchQueue.main.async { [weak owner] in
                        guard let owner, token == owner.generation else { return }
                        owner.receive(reading)
                    }
                }
            }
            let route = AudioRoute(input:sound,volume:volume)
            worker.async {
                do {
                    try p.configure(v,a,m,route:route)
                    p.session.startRunning()
                    guard p.session.isRunning else { throw Problem("開始失敗 • 使用中または接続を確認") }
                    let initial = p.applyAfterStart(v,m)
                    queue.asyncAfter(deadline:.now()+3) { [weak p = p] in p?.fallbackIfNeeded(v,m) }
                    DispatchQueue.main.async {
                        guard token == self.generation else { return }
                        self.live = true
                        self.status = "LIVE"
                        self.diagnostics = initial
                        self.lastFrame = Date()
                        self.adjust()
                        self.watch(token)
                    }
                } catch {
                    DispatchQueue.main.async { if token == self.generation { self.stop(error.localizedDescription) } }
                }
            }
        }
    }
    func receive(_ reading:Diagnostics) {
        if let r = reading.received, !recording {
            let fps = reading.verified ? 1/reading.shortest.seconds : 1/reading.target.seconds
            prepareMovie(MovieFormat(width:r.signal.width,height:r.signal.height,fps:fps))
        }
        diagnostics = reading
        lastFrame = Date()
        stalled = false
    }
    @Published var stalled = false
    func watch(_ token:Int) {
        DispatchQueue.main.asyncAfter(deadline:.now()+2) {
            guard self.generation == token else { return }
            self.stalled = Date().timeIntervalSince(self.lastFrame) > 6
            if self.stalled { self.endMovie("入力信号が途切れました") }
            self.watch(token)
        }
    }
    func save(_ target:URL? = nil) {
        guard let frame = pipe?.frames.snapshot()?.adjusted(range) else { notice = "入力フレームがありません"; return }
        var url = target
        if url == nil {
            let panel = NSSavePanel()
            panel.allowedContentTypes = [.png]
            panel.nameFieldStringValue = "UVC-\(Int(Date().timeIntervalSince1970)).png"
            guard panel.runModal() == .OK else { return }
            url = panel.url
        }
        guard let url else { return }
        DispatchQueue.global(qos:.userInitiated).async {
            do {
                try Frames.save(frame,to:url)
                DispatchQueue.main.async { self.notice = "保存完了 • "+url.lastPathComponent }
            } catch {
                DispatchQueue.main.async { self.notice = "PNG保存失敗 • "+error.localizedDescription }
            }
        }
    }
}

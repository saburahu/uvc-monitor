import SwiftUI
import AVFoundation

func clockText(_ seconds:Int)->String {
    let s = max(0,seconds)
    return String(format:"%02d:%02d:%02d",s/3600,s/60%60,s%60)
}

@MainActor
extension Monitor {
    var plan:MoviePlan? {
        guard let format = movieFormat,let hardware = codecs[codec] else {return nil}
        return MoviePlan(format:format,codec:codec,quality:quality,hardware:hardware,
                         audio:!sound.isEmpty,range:range,folder:folder,destinationID:destinationID)
    }
    var canRecord:Bool { !finalizing && (recording || (pipe != nil && plan != nil && folderChecked && folderWarning == nil && !stalled)) }
    var estimate:String {
        guard let plan else {
            if pipe == nil {return "モニターを開始すると録画できます"}
            if probing || movieFormat == nil {return "録画形式を確認中…"}
            return "この解像度で利用できるエンコーダーがありません"
        }
        let f = plan.format
        let rate = Double(plan.bits)/8
        let free = space.map { "残り約 "+clockText(Int(Double(max(0,$0-plan.reserve))/rate)) } ?? "保存先を確認してください"
        return String(format:"%d×%d  %.2f fps  •  %@  •  約%.1f GB/時  •  %@",f.width,f.height,f.fps,
                      plan.hardware ? "ハードウェア" : "ソフトウェア",rate*3600/1e9,free)
    }
    func prepareMovie(_ f:MovieFormat) {
        guard movieFormat != f, !recording else {return}
        movieFormat = f
        probing = true
        codecs = [:]
        let token = generation
        worker.async {
            var options = [MovieCodec:Bool]()
            for codec in MovieCodec.allCases {
                if f.supports(codec,hardware:true) {options[codec]=true}
                else if codec == .h264 && f.supports(codec,hardware:false) {options[codec]=false}
            }
            let supported = options
            DispatchQueue.main.async {
                guard self.generation == token, self.movieFormat == f else {return}
                self.codecs = supported
                let saved = MovieCodec(rawValue:self.prefs.string(forKey:"movieCodec") ?? "") ?? .hevc
                self.codec = supported[saved] != nil ? saved : (supported[.hevc] != nil ? .hevc : .h264)
                self.probing = false
                self.updateSpace()
            }
        }
    }
    var folderWarning:String? {
        guard folderChecked else {return nil}
        guard let space else {return "保存先が異なるか書き込めません。接続を確認し、必要なら保存先を選び直してください"}
        return space <= (plan?.reserve ?? 0) ? "保存先の空き容量が不足しています" : nil
    }
    func updateSpace() {
        folderCheckID += 1
        let id = folderCheckID, target = folder, expected = destinationID
        DispatchQueue.global(qos:.utility).async { [weak self] in
            let capacity = try? MoviePlan.capacity(target,expected)
            DispatchQueue.main.async { [weak self] in
                guard let self, self.folderCheckID == id else {return}
                if self.space != capacity {self.space=capacity}
                if !self.folderChecked {self.folderChecked=true}
                // During recording the writer performs its own checks.
                DispatchQueue.main.asyncAfter(deadline:.now()+2) { [weak self] in
                    guard let self, self.folderCheckID == id, !self.recording else {return}
                    self.updateSpace()
                }
            }
        }
    }
    func useFolder(_ url:URL) {
        guard !recording else {return}
        folderChecked=false
        space=nil
        destinationID = (try? MoviePlan.identity(url)) ?? ""
        prefs.set(destinationID.hasPrefix("session-") ? "" : destinationID,forKey:"movieDestinationID")
        folder=url
        prefs.set(url.path,forKey:"movieFolder")
        updateSpace()
    }
    func resetFolder() {
        useFolder(FileManager.default.urls(for:.moviesDirectory,in:.userDomainMask)[0])
    }
    func selectFolder() {
        let panel = NSOpenPanel()
        panel.canChooseDirectories = true
        panel.canChooseFiles = false
        panel.canCreateDirectories = true
        panel.directoryURL = space == nil ? nil : folder
        panel.prompt = "録画先にする"
        if panel.runModal() == .OK,let url = panel.url {
            useFolder(url)
        }
    }
    func toggleMovie() {
        if recording {endMovie();return}
        guard canRecord,let plan,let p = pipe else {return}
        if plan.audio && !p.audioCapture {notice="録音用の音声入力が利用できません。音声なしで録画するには入力を「なし」にしてください。";return}
        guard p.frames.snapshot() != nil else {notice="入力フレームを待っています";return}
        let duration = minutes == -1 ? (Int(customMinutes) ?? -1) : minutes
        guard (0...10080).contains(duration), minutes != -1 || duration>0 else {notice="録画時間は1〜10080分で指定してください";return}
        limit = duration*60
        elapsed = 0
        recording = true
        movieInfo = "録画準備中…"
        worker.async {
            let result = Result {try Movie(plan)}
            DispatchQueue.main.async {
                switch result {
                case .success(let movie):
                    self.attach(movie,p)
                case .failure(let e):
                    self.finishedMovie("録画開始失敗 • "+e.localizedDescription)
                }
            }
        }
    }
    private func attach(_ writer:Movie,_ p:Pipeline) {
        movie=writer
        writer.setLimit(limit)
        writer.completed = { [weak self] text in DispatchQueue.main.async {self?.finishedMovie(text)} }
        writer.report = { [weak self] drops,bytes in
            DispatchQueue.main.async {
                guard let self, self.recording, !self.finalizing else {return}
                self.movieInfo=String(format:"%.1f MB",Double(bytes)/1e6)+(drops>0 ? "  ⚠︎ \(drops)フレーム落ち" : "")
            }
        }
        guard !finalizing,pipe === p else {writer.stop();return}
        movieInfo = "録画中"
        recordingStart = ProcessInfo.processInfo.systemUptime
        let frames = p.frames
        if pattern != nil,let image=frames.snapshot() {
            let timer = DispatchSource.makeTimerSource(queue:frames.queue)
            let origin = CACurrentMediaTime()
            timer.schedule(deadline:.now(),repeating:1.0/30)
            timer.setEventHandler {
                let tick = Int64(((CACurrentMediaTime()-origin)*30).rounded())
                writer.frame(image,CMTime(value:tick,timescale:30))
            }
            demoTimer = timer
            timer.resume()
        } else {
            frames.queue.sync {frames.movie=writer}
        }
        let timer = DispatchSource.makeTimerSource(queue:.main)
        timer.schedule(deadline:.now(),repeating:0.2)
        timer.setEventHandler { [weak self] in
            guard let self else {return}
            let seconds = Int(ProcessInfo.processInfo.systemUptime-self.recordingStart)
            if self.limit>0 && seconds>=self.limit {self.endMovie("指定時間に到達");return}
            if seconds != self.elapsed {self.elapsed=seconds; writer.check()}
        }
        movieTimer=timer
        timer.resume()
    }
    func extend(_ seconds:Int) {
        guard recording,!finalizing else {return}
        limit = seconds == 0 ? 0 : (limit == 0 ? elapsed : limit)+seconds
    }
    func detachMovie() {
        movieTimer?.cancel()
        movieTimer=nil
        demoTimer?.cancel()
        demoTimer=nil
        if let frames = pipe?.frames {frames.queue.sync {frames.movie=nil}}
    }
    func endMovie(_ reason:String = "") {
        guard recording,!finalizing else {return}
        finalizing=true
        movieInfo="保存中…"
        detachMovie()
        movie?.stop(reason)
    }
    func finishedMovie(_ text:String) {
        detachMovie()
        movie=nil
        recording=false
        finalizing=false
        movieInfo=text
        folderChecked=false
        updateSpace()
        if quitting {NSApp.reply(toApplicationShouldTerminate:true)}
        else if !text.hasPrefix("保存完了") || text.components(separatedBy:" • ").count > 2 && !text.hasSuffix("指定時間に到達") {notice=text}
    }
}

@MainActor final class QuitGuard:NSObject,NSApplicationDelegate {
    weak var monitor:Monitor?
    private var testWindow:NSWindow?
    func applicationDidFinishLaunching(_ notification:Notification) {
        guard testPath != nil else {return}
        // A background test launch can have no restored SwiftUI scene.
        DispatchQueue.main.asyncAfter(deadline:.now()+1) {
            guard self.monitor == nil else {return}
            let model = Monitor()
            self.monitor=model
            let window=NSWindow(contentViewController:NSHostingController(rootView:Screen(m:model)))
            window.title="UVC Monitor"
            window.setContentSize(NSSize(width:1000,height:680))
            self.testWindow=window
            window.makeKeyAndOrderFront(nil)
        }
    }
    func applicationShouldTerminate(_ sender:NSApplication)->NSApplication.TerminateReply {
        guard let m=monitor,m.recording else {return .terminateNow}
        m.quitting=true
        m.endMovie()
        return .terminateLater
    }
}

struct RecordingPanel:View {
    @ObservedObject var m:Monitor
    var body:some View {
        VStack(alignment:.leading,spacing:7) {
            HStack(spacing:10) {
                if m.recording {
                    Text(clockText(m.elapsed)).monospacedDigit()
                    Text(m.limit == 0 ? "制限なし" : "残り "+clockText(m.limit-m.elapsed)).monospacedDigit()
                    Button("＋15分"){m.extend(900)}
                    Button("＋30分"){m.extend(1800)}
                    Button("制限なし"){m.extend(0)}.disabled(m.limit == 0)
                } else {
                    Picker("録画",selection:Binding(get:{m.codec},set:{m.codec=$0;m.prefs.set($0.rawValue,forKey:"movieCodec");m.updateSpace()})) {
                        ForEach(MovieCodec.allCases,id:\.self){ c in
                            Text(c.rawValue).tag(c).disabled(m.movieFormat != nil && m.codecs[c] == nil)
                        }
                    }.fixedSize()
                    Picker("画質",selection:$m.quality) {
                        ForEach(Quality.allCases,id:\.self){ Text($0.rawValue).tag($0) }
                    }.labelsHidden().fixedSize().help("録画画質")
                    Picker("時間",selection:$m.minutes) {
                        Text("制限なし").tag(0)
                        ForEach([15,30,60,120,180],id:\.self){ Text("\($0)分").tag($0) }
                        Text("指定…").tag(-1)
                    }.fixedSize()
                    if m.minutes == -1 {
                        TextField("分",text:$m.customMinutes).frame(width:52)
                        Text("分")
                    }
                }
                Spacer()
                Button(action:m.toggleMovie) {
                    Label(m.recording ? "録画停止" : "録画開始",systemImage:m.recording ? "stop.fill" : "record.circle")
                }.buttonStyle(.borderedProminent).tint(.red).disabled(!m.canRecord).help("⌘R")
            }.disabled(m.finalizing)
            HStack {
                Button(action:m.selectFolder){Label(m.folder.lastPathComponent,systemImage:"folder")}
                    .lineLimit(1).frame(maxWidth:155,alignment:.leading).help(m.folder.path).disabled(m.recording)
                if !m.recording, let warning=m.folderWarning {
                    Label(warning,systemImage:"exclamationmark.triangle.fill").foregroundStyle(.red)
                    Button("ムービーフォルダに戻す"){m.resetFolder()}
                } else {
                Text(m.recording ? m.movieInfo : (m.folderChecked ? m.estimate : "保存先を確認中…")).lineLimit(1).minimumScaleFactor(0.8)
                    .foregroundStyle(m.movieInfo.contains("落ち") && m.recording ? Color.orange : Color.secondary)
                }
                Spacer()
                if !m.recording && m.folderWarning == nil && m.movieInfo.hasPrefix("保存完了") {
                    Button("保存先を開く"){ NSWorkspace.shared.open(m.folder) }.help(m.movieInfo)
                }
            }.font(.caption)
        }
    }
}

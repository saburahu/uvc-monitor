import SwiftUI
import AVFoundation

enum DisplayAspect:String,CaseIterable {
    case original, wide, standard
    var label:String {
        switch self {
        case .original: return "入力のまま"
        case .wide: return "16:9"
        case .standard: return "4:3"
        }
    }
    var ratio:CGFloat? {
        switch self {
        case .original: return nil
        case .wide: return 16/9
        case .standard: return 4/3
        }
    }
    func frame(in bounds:CGRect) -> CGRect {
        guard let ratio, !bounds.isEmpty else { return bounds }
        return AVMakeRect(aspectRatio:CGSize(width:ratio,height:1), insideRect:bounds)
    }
}

struct Screen:View {
    @ObservedObject var m:Monitor
    var controls:some View {
        VStack(spacing:10) {
            HStack {
                Picker("映像",selection:Binding(get:{m.video},set:{m.choose($0)})) {
                    Text("未選択").tag("")
                    Text("合成テスト").tag(demo)
                    ForEach(m.videos,id:\.uniqueID) { Text($0.localizedName).tag($0.uniqueID) }
                }
                Picker("形式",selection:$m.mode) {
                    if m.video == demo { Text(barsName).tag(barsName); Text(rampName).tag(rampName) } else if m.modes.isEmpty { Text("—").tag("") }
                    ForEach(m.modes,id:\.name) { Text($0.name).tag($0.name) }
                }.onChange(of:m.mode) { s in if !s.isEmpty { m.prefs.set(s,forKey:"mode"+m.video) } }
                Button("再検出"){ m.refresh() }.disabled(testPath != nil)
            }.disabled(m.pipe != nil)
            HStack {
                Picker("音声",selection:Binding(get:{m.sound},set:{m.sound = $0; m.prefs.set($0,forKey:"audio"+m.video)})) {
                    Text("なし").tag("")
                    ForEach(m.sounds,id:\.uniqueID) { Text($0.localizedName).tag($0.uniqueID) }
                }.disabled(m.selected == nil || m.pipe != nil)
                Toggle("消音",isOn:$m.muted).onChange(of:m.muted){ _ in m.adjust()}
                Slider(value:$m.level).frame(width:110).onChange(of:m.level){ _ in m.adjust()}
                Button(m.pipe == nil ? "開始" : "停止"){ if m.pipe == nil { m.start() } else { m.stop() } }
                    .disabled(m.video.isEmpty).keyboardShortcut(.return,modifiers:.command)
                Button("PNG保存"){m.save()}.disabled(m.pipe == nil)
                Button("全画面"){NSApp.keyWindow?.toggleFullScreen(nil)}
            }
            HStack {
                Picker("入力レンジ",selection:$m.range) {
                    ForEach(InputRange.allCases,id:\.self) { Text($0.rawValue).tag($0) }
                }.fixedSize()
                .disabled(m.recording)
                Text(m.rangeLabel).font(.caption)
                Spacer()
            }
            HStack {
                if let d = m.diagnostics {
                    VStack(alignment:.leading,spacing:4) {
                        HStack {
                            Text("設定   " + m.mode)
                            Label(d.result,systemImage:d.matches ? "checkmark.circle" : "exclamationmark.triangle")
                                .foregroundStyle(d.matches ? Color.green : Color.orange)
                        }
                        Text("機器   " + d.deviceLabel)
                        HStack {
                            Text(m.stalled ? "受信待ち • 入力信号を確認してください" : "実測   " + (d.received?.label ?? "—"))
                            Text(m.stalled ? "" : d.notes).foregroundStyle(.orange)
                        }
                    }.monospacedDigit()
                } else { Text(m.status) }
                Spacer()
                Picker("縦横比",selection:$m.aspect) {
                    ForEach(DisplayAspect.allCases,id:\.self) { Text($0.label).tag($0) }
                }.fixedSize().help("映像全体を指定比率で表示します。PNGは原寸です。")
                Text("表示切替  ⌘I").foregroundStyle(.secondary)
            }.font(.caption)
            Divider()
            RecordingPanel(m:m)
        }.padding(12).background(.regularMaterial)
    }
    var body:some View {
        VStack(spacing:0) {
            ZStack {
                Color.black
                if let p = m.pipe, m.live || m.pattern != nil {
                    Preview(frames:p.frames,aspect:m.aspect,mode:m.range).frame(minWidth:0,maxWidth:.infinity,minHeight:0,maxHeight:.infinity).id(ObjectIdentifier(p))
                } else {
                    VStack(spacing:14) {
                        Image(systemName:"display").font(.system(size:46))
                        Text("UVC Monitor").font(.title)
                        Text("映像にはカメラ、音声にはマイクの許可が必要です。開始前に入力を確認してください。").foregroundStyle(.secondary)
                    }
                }
            }.overlay(alignment:.topLeading) {
                if m.recording {
                    HStack(spacing:6) {
                        Circle().fill(Color.red).frame(width:9,height:9)
                        Text(m.finalizing ? "保存中…" : "REC "+clockText(m.elapsed))
                        if m.limit > 0 { Text("残り "+clockText(m.limit-m.elapsed)) }
                    }.font(.caption.monospacedDigit()).foregroundStyle(.white).padding(8)
                     .background(Color.black.opacity(0.72),in:Capsule()).padding(12).allowsHitTesting(false)
                }
            }.contentShape(Rectangle()).onTapGesture(count:2){ m.clean.toggle() }
            if !m.clean { controls }
        }.frame(minWidth:740,minHeight:430).preferredColorScheme(.dark)
        .alert(m.notice,isPresented:Binding(get:{ !m.notice.isEmpty && testPath == nil },set:{_ in m.notice = ""})){ Button("OK"){} }
        .onDisappear { m.stop() }
        .onAppear { if let path = testPath { Task { await check(m,path) } } }
    }
}
@main struct MonitorApp:App {
    @NSApplicationDelegateAdaptor(QuitGuard.self) var quitGuard
    @StateObject var monitor = Monitor()
    var body:some Scene {
        #if arch(x86_64) || TEST_MONTEREY_UI
        WindowGroup("UVC Monitor") { Screen(m:monitor).onAppear {quitGuard.monitor=monitor} }
            .commands {
                CommandGroup(replacing:.newItem) {}
                monitorCommands
            }
        #else
        Window("UVC Monitor",id:"monitor") { Screen(m:monitor).onAppear {quitGuard.monitor=monitor} }
            .defaultSize(width:1000,height:680)
            .commands { monitorCommands }
        #endif
    }
    private var monitorCommands:some Commands {
        CommandMenu("モニター") {
            Button(monitor.recording ? "録画停止" : "録画開始"){monitor.toggleMovie()}.keyboardShortcut("r").disabled(!monitor.canRecord)
            Button("録画を15分延長"){monitor.extend(900)}.disabled(!monitor.recording || monitor.finalizing)
            Button("録画を30分延長"){monitor.extend(1800)}.disabled(!monitor.recording || monitor.finalizing)
            Button("録画時間を制限なしに変更"){monitor.extend(0)}.disabled(!monitor.recording || monitor.finalizing)
            Divider()
            Button("PNG保存"){monitor.save()}.keyboardShortcut("s").disabled(monitor.pipe == nil)
            Picker("縦横比",selection:$monitor.aspect) {
                ForEach(DisplayAspect.allCases,id:\.self) { Text($0.label).tag($0) }
            }
            Button("操作パネル切替"){monitor.clean.toggle()}.keyboardShortcut("i")
        }
    }
}

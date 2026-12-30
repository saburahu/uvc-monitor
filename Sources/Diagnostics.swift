import AVFoundation

func fourCC(_ value:UInt32) -> String {
    String(decoding:withUnsafeBytes(of:value.bigEndian){Array($0)},as:UTF8.self)
}

struct Signal: Equatable {
    let width:Int, height:Int, code:UInt32
    var label:String { "\(width)×\(height)  \(fourCC(code))" }
    static func read(_ format:AVCaptureDevice.Format) -> Signal {
        let desc = format.formatDescription
        return Signal(width:Int(desc.dimensions.width),height:Int(desc.dimensions.height),code:desc.mediaSubType.rawValue)
    }
}

struct Reading {
    let signal:Signal
    let fps:Double
    var label:String { signal.label + String(format:"  %.2f fps",fps) }
}

struct Diagnostics {
    let active:Signal
    let shortest:CMTime, longest:CMTime
    let target:CMTime
    let sameFormat:Bool
    let received:Reading?
    var verified:Bool { shortest.isNumeric && longest.isNumeric && shortest.seconds > 0 && longest.seconds > 0 }
    var matches:Bool { verified && sameFormat && shortest == target && longest == target }
    var deviceLabel:String {
        guard verified else { return active.label + "  fps不明" }
        let range = shortest == longest ? "" : String(format:"%.3f–",1/longest.seconds)
        return active.label + "  " + range + String(format:"%.3f fps",1/shortest.seconds)
    }
    var result:String {
        if !sameFormat { return "機器の形式が選択と不一致" }
        if !verified { return "機器のfpsを確認できません" }
        if !matches { return "機器のfps設定が不一致" }
        return "機器設定は選択と一致"
    }
    var notes:String {
        guard let r = received else { return "計測中…" }
        var items = [String]()
        if r.signal.width != active.width || r.signal.height != active.height { items.append("受信寸法が異なります") }
        if r.signal.code != active.code { items.append("出力で形式変換あり") }
        if verified && (r.fps < 0.95/longest.seconds || r.fps > 1.05/shortest.seconds) { items.append("受信fpsに差あり") }
        return items.joined(separator:" • ")
    }
    static func read(_ device:AVCaptureDevice,_ mode:Mode,_ received:Reading?) -> Diagnostics {
        let format = device.activeFormat
        return Diagnostics(active:.read(format),shortest:device.activeVideoMinFrameDuration,
                           longest:device.activeVideoMaxFrameDuration,target:mode.duration,
                           sameFormat:format == mode.format,received:received)
    }
}

// Only the device readback drives reconfiguration. Output conversion and
// transient delivery jitter must not restart the capture graph.
struct ModePolicy {
    enum Action { case accept, retry, reject }
    private var retries = 0
    mutating func action(_ reading:Diagnostics) -> Action {
        if reading.matches { return .accept }
        guard retries < 2 else { return .reject }
        retries += 1
        return .retry
    }
}

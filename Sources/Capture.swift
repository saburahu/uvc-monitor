import AVFoundation
import CoreAudio
import CoreImage
import AppKit

struct Mode {
    let format: AVCaptureDevice.Format
    let duration: CMTime
    let name: String
    static func list(_ device: AVCaptureDevice) -> [Mode] {
        var result = [Mode]()
        for (i,f) in device.formats.enumerated() {
            let desc = f.formatDescription
            let d = desc.dimensions
            let code = String(decoding: withUnsafeBytes(of: desc.mediaSubType.rawValue.bigEndian) { Array($0) }, as: UTF8.self)
            for r in f.videoSupportedFrameRateRanges {
                var times = [r.minFrameDuration]
                if r.maxFrameDuration != r.minFrameDuration {
                    times.append(r.maxFrameDuration)
                    for fps in [24,25,30,50,60,120] where Double(fps) > r.minFrameRate && Double(fps) < r.maxFrameRate {
                        times.append(CMTime(value: 1, timescale: Int32(fps)))
                    }
                }
                for t in times where t.seconds > 0 {
                    let rate = String(format: "%.3f", 1/t.seconds)
                    result.append(Mode(format:f, duration:t, name:"#\(i+1)  \(d.width)×\(d.height)  \(code)  \(rate) fps"))
                }
            }
        }
        return result
    }
}

struct Problem: LocalizedError {
    let message: String
    init(_ s:String) { message = s }
    var errorDescription:String? { message }
}

final class Frames: NSObject, AVCaptureVideoDataOutputSampleBufferDelegate, AVCaptureAudioDataOutputSampleBufferDelegate {
    // Access only on the common serial sample queue.
    var movie: Movie?
    func captureOutput(_ output: AVCaptureOutput, didDrop sampleBuffer: CMSampleBuffer, from connection: AVCaptureConnection) {
        movie?.missed()
    }
    let queue = DispatchQueue(label:"monitor.frames", qos:.userInteractive)
    private var latest: SourceFrame?
    var redraw:(@MainActor ()->Void)?
    private var pending = false
    func supply(_ source:SourceFrame) {
        latest = source
        guard !pending, let redraw else {return}
        pending = true
        DispatchQueue.main.async {
            redraw()
            self.queue.async { self.pending = false }
        }
    }
    private var start:Double?
    private var count = 0
    var report: ((Reading)->Void)?
    func captureOutput(_ output: AVCaptureOutput, didOutput sampleBuffer: CMSampleBuffer, from connection: AVCaptureConnection) {
        if output is AVCaptureAudioDataOutput { movie?.samples(sampleBuffer); return }
        guard let pixel = sampleBuffer.imageBuffer else { return }
        let frame = SourceFrame(pixel,description:sampleBuffer.formatDescription)
        supply(frame)
        movie?.frame(frame,sampleBuffer.presentationTimeStamp)
        let now = CACurrentMediaTime()
        guard let start else { self.start = now; return }
        count += 1
        if now-start >= 1 {
            let signal = Signal(width:CVPixelBufferGetWidth(pixel),height:CVPixelBufferGetHeight(pixel),
                                code:CVPixelBufferGetPixelFormatType(pixel))
            report?(Reading(signal:signal,fps:Double(count)/(now-start)))
            self.start = now
            count = 0
        }
    }
    func snapshot() -> SourceFrame? { queue.sync { latest } }
    func synthetic(ramp:Bool) -> Bool {
        let colors:[CIColor] = [.white,.yellow,.cyan,.green,.magenta,.red,.blue,.black]
        var image = CIImage.empty()
        for (i,c) in colors.enumerated() {
            image = CIImage(color:c).cropped(to:CGRect(x:i*240,y:0,width:240,height:1080)).composited(over:image)
        }
        if ramp {
            var bytes = [UInt8]()
            for top in [true,false] {
                for x in 0..<1920 {
                    let n = UInt8(top ? steps[x/120] : x*256/1920)
                    bytes += [n,n,n,255]
                }
            }
            var data = Data()
            for y in 0..<1080 {
                let i = y < 720 ? 0 : 7680
                data.append(contentsOf:bytes[i..<i+7680])
            }
            image = CIImage(bitmapData:data,bytesPerRow:7680,size:CGSize(width:1920,height:1080),format:.RGBA8,colorSpace:srgb)
        }
        queue.sync { supply(SourceFrame(image)) }
        return true
    }
    static func save(_ image:CIImage, to url:URL) throws {
        guard let data = CIContext(options:renderOptions).pngRepresentation(of:image, format:.RGBA8, colorSpace:CGColorSpace(name:CGColorSpace.sRGB)!) else { throw Problem("PNG変換失敗") }
        try data.write(to:url,options:.atomic)
    }
}

// Native delivery can also mean compressed samples without a CVPixelBuffer.
// Restrict it to common Core Image compatible uncompressed formats.
func prefersNative(_ code:OSType) -> Bool {
    switch code {
    case kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange,
         kCVPixelFormatType_420YpCbCr8BiPlanarFullRange,
         kCVPixelFormatType_422YpCbCr8_yuvs,
         kCVPixelFormatType_422YpCbCr8,
         kCVPixelFormatType_32BGRA: return true
    default: return false
    }
}

final class Pipeline: @unchecked Sendable {
    let session = AVCaptureSession()
    // On macOS committing another session transaction can restore the preset.
    // Apply once directly after startRunning; subsequent reports are read-only.
    func applyAfterStart(_ video:AVCaptureDevice,_ mode:Mode) -> Diagnostics {
        do {
            try apply(video,mode)
        } catch {
            // A busy or disconnected device must not tear down a working preview.
            return .read(video,mode,nil)
        }
        return .read(video,mode,nil)
    }
    private let data = AVCaptureVideoDataOutput()
    private var nativeRequested = false
    // Called on the serial session queue once, never in the frame callback.
    func fallbackIfNeeded(_ video:AVCaptureDevice, _ mode:Mode) {
        guard session.isRunning, nativeRequested, frames.snapshot() == nil else { return }
        nativeRequested = false
        data.videoSettings = nil
        // Changing output settings may reset the device to the session preset.
        _ = applyAfterStart(video,mode)
    }
    private let audioData = AVCaptureAudioDataOutput()
    private(set) var audioCapture = false
    let audio = AVCaptureAudioPreviewOutput()
    let frames = Frames()
    func configure(_ video:AVCaptureDevice, _ sound:AVCaptureDevice?, _ mode:Mode, route:AudioRoute) throws {
        nativeRequested = prefersNative(mode.format.formatDescription.mediaSubType.rawValue)
        if nativeRequested { data.videoSettings = [:] }
        try connect(video,sound,route:route)
        try apply(video,mode)
    }
    private func connect(_ video:AVCaptureDevice,_ sound:AVCaptureDevice?,route:AudioRoute) throws {
        guard route.input == (sound?.uniqueID ?? "") else { throw Problem("音声入力を再選択してください") }
        session.beginConfiguration()
        defer { session.commitConfiguration() }
        for device in [video,sound].compactMap({$0}) {
            guard device.isConnected && !device.isInUseByAnotherApplication else { throw Problem("切断または使用中です。再接続・他アプリ終了後に再開してください") }
            let input = try AVCaptureDeviceInput(device:device)
            guard session.canAddInput(input) else { throw Problem("入力を追加できません") }
            session.addInput(input)
        }
        data.alwaysDiscardsLateVideoFrames = true
        data.setSampleBufferDelegate(frames,queue:frames.queue)
        guard session.canAddOutput(data) else { throw Problem("映像出力を追加できません") }
        session.addOutput(data)
        if route.enabled {
            guard session.canAddOutput(audio) else { throw Problem("音声出力を追加できません") }
            audio.outputDeviceUniqueID = route.outputID
            audio.volume = route.volume
            session.addOutput(audio)
            if session.canAddOutput(audioData) {
                audioData.setSampleBufferDelegate(frames,queue:frames.queue)
                session.addOutput(audioData)
                audioCapture = true
            }
        }
    }
    private func apply(_ video:AVCaptureDevice,_ mode:Mode) throws {
        guard video.isConnected, video.formats.contains(mode.format),
              mode.format.videoSupportedFrameRateRanges.contains(where:{
                  mode.duration >= $0.minFrameDuration && mode.duration <= $0.maxFrameDuration
              }) else { throw Problem("形式を再選択してください") }
        let batch = !session.isRunning
        if batch { session.beginConfiguration() }
        defer { if batch { session.commitConfiguration() } }
        try video.lockForConfiguration()
        defer { video.unlockForConfiguration() }
        video.activeFormat = mode.format
        video.activeVideoMinFrameDuration = mode.duration
        video.activeVideoMaxFrameDuration = mode.duration
    }
}

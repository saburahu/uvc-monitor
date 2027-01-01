@preconcurrency import AVFoundation
import VideoToolbox
import CoreImage

enum MovieCodec: String, CaseIterable {
    case hevc = "HEVC", h264 = "H.264"
    var type: AVVideoCodecType { self == .hevc ? .hevc : .h264 }
}
enum Quality: String, CaseIterable {
    case high = "高画質", standard = "標準", long = "長時間"
}

struct MovieFormat: Equatable {
    let width: Int, height: Int, fps: Double
    // Interpolate by pixel rate, retaining the preset targets at common input modes.
    func rate(_ codec: MovieCodec, _ quality: Quality) -> Int {
        let points: [(Double,[Double],[Double])] = [
            (10368000,[6,3,1.5],[3,1.6,0.8]),
            (27648000,[8,4,2],[5,2.5,1.2]),
            (55296000,[12,6,3],[8,4,2]),
            (62208000,[16,8,4],[10,5,2.5]),
            (124416000,[24,12,6],[15,8,4]),
            (221184000,[40,20,10],[25,13,6]),
            (248832000,[60,30,15],[40,20,10]),
            (497664000,[96,48,24],[60,32,16])
        ]
        let i = quality == .high ? 0 : quality == .standard ? 1 : 2
        let x = Double(width*height) * (abs(fps-fps.rounded()) < 0.1 ? fps.rounded() : fps)
        var last = (0.0,0.0)
        for (pixels,avc,hevc) in points {
            let y = (codec == .hevc ? hevc : avc)[i]
            if x <= pixels {
                return Int(max(0.5,last.1 + (y-last.1)*(x-last.0)/(pixels-last.0))*1e6)
            }
            last = (pixels,y)
        }
        return Int(last.1*x/last.0*1e6)
    }

    func supports(_ codec: MovieCodec, hardware: Bool) -> Bool {
        var session: VTCompressionSession?
        let spec = [kVTVideoEncoderSpecification_RequireHardwareAcceleratedVideoEncoder as String: hardware,
                    kVTVideoEncoderSpecification_EnableHardwareAcceleratedVideoEncoder as String: hardware]
        let status = VTCompressionSessionCreate(allocator:nil,width:Int32(width),height:Int32(height),
            codecType:codec == .hevc ? kCMVideoCodecType_HEVC : kCMVideoCodecType_H264,
            encoderSpecification:spec as CFDictionary,imageBufferAttributes:nil,
            compressedDataAllocator:nil,outputCallback:nil,refcon:nil,compressionSessionOut:&session)
        guard status == noErr, let session else { return false }
        defer { VTCompressionSessionInvalidate(session) }
        VTSessionSetProperty(session,key:kVTCompressionPropertyKey_RealTime,value:kCFBooleanTrue)
        VTSessionSetProperty(session,key:kVTCompressionPropertyKey_ExpectedFrameRate,value:fps as NSNumber)
        return VTCompressionSessionPrepareToEncodeFrames(session) == noErr
    }
}

struct MoviePlan {
    let format: MovieFormat, codec: MovieCodec, quality: Quality
    let hardware: Bool, audio: Bool, range: InputRange, folder: URL
    let destinationID: String
    static func identity(_ folder:URL) throws -> String {
        let url = URL(fileURLWithPath:folder.path,isDirectory:true).resolvingSymlinksInPath()
        let attrs = try FileManager.default.attributesOfItem(atPath:url.path)
        guard let inode = attrs[.systemFileNumber] as? NSNumber,
              let device = attrs[.systemNumber] as? NSNumber else {throw Problem("録画先を識別できません")}
        let uuid = try url.resourceValues(forKeys:[.volumeUUIDStringKey]).volumeUUIDString
        return (uuid ?? "session-"+device.stringValue)+"/"+inode.stringValue
    }
    var bits: Int { format.rate(codec,quality) + (audio ? 192000 : 0) }
    var reserve: Int64 { max(128_000_000,Int64(bits)*3) }
    func available() throws -> Int64 {
        return try Self.capacity(folder,destinationID)-reserve
    }
    static func capacity(_ folder:URL,_ expected:String) throws -> Int64 {
        guard !expected.isEmpty,try identity(folder) == expected else {
            throw Problem("保存先ディスクまたはフォルダが異なります。保存先を選び直してください")
        }
        // Avoid cached URL properties after a volume disappears or remounts.
        let current = URL(fileURLWithPath:folder.path,isDirectory:true)
        let values = try current.resourceValues(forKeys:[.volumeAvailableCapacityKey,.isDirectoryKey,.isWritableKey])
        guard values.isDirectory == true, values.isWritable == true, let space = values.volumeAvailableCapacity else {
            throw Problem("録画先を確認してください")
        }
        return Int64(space)
    }
}

// Only the encoding queue touches AVAssetWriter. Never block a capture callback.
final class Movie: @unchecked Sendable {
    let plan: MoviePlan
    let url: URL
    private let writer: AVAssetWriter
    private let video: AVAssetWriterInput
    private let audio: AVAssetWriterInput?
    private let adaptor: AVAssetWriterInputPixelBufferAdaptor
    private let queue = DispatchQueue(label:"monitor.movie",qos:.userInitiated)
    private let slots = DispatchSemaphore(value:4)
    private let audioSlots = DispatchSemaphore(value:32)
    private let context = CIContext(options:renderOptions)
    private let color = CGColorSpace(name:CGColorSpace.itur_709)!
    private var start: CMTime?
    private var last: CMTime?
    private var lastAudio: CMTime?
    private var audioEnd: CMTime?
    private var ending = false
    private var drops = 0
    private var lastWrite = Date()
    var report: ((Int,Int64)->Void)?
    var completed: ((String)->Void)?

    init(_ plan: MoviePlan) throws {
        self.plan = plan
        guard try plan.available()>0 else {throw Problem("録画先の空き容量が不足しています")}
        let stamp = DateFormatter()
        stamp.locale = Locale(identifier:"en_US_POSIX")
        stamp.dateFormat = "yyyyMMdd_HHmmss"
        let base = "UVC_"+stamp.string(from:Date())
        var output = plan.folder.appendingPathComponent(base+".mp4")
        var index = 1
        while FileManager.default.fileExists(atPath:output.path) {
            output = plan.folder.appendingPathComponent(base+"-\(index).mp4")
            index += 1
        }
        url = output
        let f = plan.format
        writer = try AVAssetWriter(outputURL:output,fileType:.mp4)
        let settings:[String:Any] = [
            AVVideoCodecKey:plan.codec.type, AVVideoWidthKey:f.width, AVVideoHeightKey:f.height,
            AVVideoEncoderSpecificationKey:[
                kVTVideoEncoderSpecification_EnableHardwareAcceleratedVideoEncoder as String:plan.hardware,
                kVTVideoEncoderSpecification_RequireHardwareAcceleratedVideoEncoder as String:plan.hardware],
            AVVideoCompressionPropertiesKey:[
                AVVideoAverageBitRateKey:f.rate(plan.codec,plan.quality),
                AVVideoExpectedSourceFrameRateKey:f.fps, AVVideoMaxKeyFrameIntervalDurationKey:2,
                AVVideoAllowFrameReorderingKey:false],
            AVVideoColorPropertiesKey:[AVVideoColorPrimariesKey:AVVideoColorPrimaries_ITU_R_709_2,
                AVVideoTransferFunctionKey:AVVideoTransferFunction_ITU_R_709_2,
                AVVideoYCbCrMatrixKey:AVVideoYCbCrMatrix_ITU_R_709_2]]
        guard writer.canApply(outputSettings:settings,forMediaType:.video) else { throw Problem("この形式では録画できません") }
        video = AVAssetWriterInput(mediaType:.video,outputSettings:settings)
        video.expectsMediaDataInRealTime = true
        video.mediaTimeScale = 60000
        adaptor = AVAssetWriterInputPixelBufferAdaptor(assetWriterInput:video,sourcePixelBufferAttributes:[
            kCVPixelBufferPixelFormatTypeKey as String:kCVPixelFormatType_32BGRA,
            kCVPixelBufferWidthKey as String:f.width,kCVPixelBufferHeightKey as String:f.height,
            kCVPixelBufferIOSurfacePropertiesKey as String:[:] as [String:Any]])
        guard writer.canAdd(video) else {throw Problem("映像を録画できません")}
        writer.add(video)
        if plan.audio {
            let track = AVAssetWriterInput(mediaType:.audio,outputSettings:[
                AVFormatIDKey:kAudioFormatMPEG4AAC,AVSampleRateKey:48000,
                AVNumberOfChannelsKey:2,AVEncoderBitRateKey:192000])
            guard writer.canAdd(track) else {throw Problem("音声を録音できません")}
            track.expectsMediaDataInRealTime = true
            writer.add(track)
            audio = track
        } else { audio = nil }
        guard writer.startWriting() else {throw writer.error ?? Problem("録画を開始できません")}
    }

    private var seconds = 0
    func setLimit(_ value:Int) {queue.async { self.seconds = value }}
    private var deadline:CMTime? {
        guard let start,seconds > 0 else {return nil}
        return start + CMTime(value:Int64(seconds),timescale:1)
    }
    func frame(_ source:SourceFrame, _ time:CMTime) {
        guard slots.wait(timeout:.now()) == .success else { missed(); return }
        queue.async {
            defer { self.slots.signal() }
            autoreleasepool { self.write(source,time) }
        }
    }
    func missed() { queue.async { if !self.ending {self.drops += 1} } }
    // AVAssetWriter concatenates PCM across a timestamp gap when encoding AAC.
    // Fill only a confirmed interruption, never advance the real-input watchdog.
    private func bridgeGap(from end:CMTime, to next:CMTime, like sample:CMSampleBuffer,
                           into track:AVAssetWriterInput) -> Bool {
        let gap = next - end
        guard gap.seconds > 0.002 else {return true}
        guard gap.seconds <= 3, let desc = sample.formatDescription,
              let asbd = CMAudioFormatDescriptionGetStreamBasicDescription(desc)?.pointee,
              asbd.mFormatID == kAudioFormatLinearPCM,
              asbd.mFormatFlags & (kAudioFormatFlagIsSignedInteger | kAudioFormatFlagIsFloat) != 0,
              (8000...384000).contains(asbd.mSampleRate) else {return false}
        let rate = CMTimeScale(asbd.mSampleRate)
        let count = Int((gap.seconds * asbd.mSampleRate).rounded())
        let format = AVAudioFormat(cmAudioFormatDescription:desc)
        guard let pcm = AVAudioPCMBuffer(pcmFormat:format,frameCapacity:AVAudioFrameCount(count)) else {return false}
        pcm.frameLength = AVAudioFrameCount(count)
        for buffer in UnsafeMutableAudioBufferListPointer(pcm.mutableAudioBufferList) {
            guard let data = buffer.mData else {return false}
            memset(data,0,Int(buffer.mDataByteSize))
        }
        var timing = CMSampleTimingInfo(duration:CMTime(value:1,timescale:rate),
                                        presentationTimeStamp:end,decodeTimeStamp:.invalid)
        var silence:CMSampleBuffer?
        guard CMSampleBufferCreate(allocator:nil,dataBuffer:nil,dataReady:false,
                  makeDataReadyCallback:nil,refcon:nil,formatDescription:desc,sampleCount:count,
                  sampleTimingEntryCount:1,sampleTimingArray:&timing,sampleSizeEntryCount:0,
                  sampleSizeArray:nil,sampleBufferOut:&silence) == noErr,let silence,
              CMSampleBufferSetDataBufferFromAudioBufferList(silence,blockBufferAllocator:nil,
                  blockBufferMemoryAllocator:nil,flags:0,bufferList:pcm.audioBufferList) == noErr,
              CMSampleBufferSetDataReady(silence) == noErr else {return false}
        return track.isReadyForMoreMediaData && track.append(silence)
    }
    func samples(_ sample:CMSampleBuffer) {
        guard audio != nil else { return }
        guard audioSlots.wait(timeout:.now()) == .success else { stop("音声の書き込みが追いつきません"); return }
        queue.async {
            defer {self.audioSlots.signal()}
            let t = sample.presentationTimeStamp
            guard let audio = self.audio, !self.ending, let start = self.start,t.isNumeric,t >= start else {return}
            if let end = self.deadline,t >= end {return}
            if let previous = self.lastAudio,t <= previous {return}
            if let previousEnd = self.audioEnd,
               !self.bridgeGap(from:previousEnd,to:t,like:sample,into:audio) {
                self.finish("音声の途絶後に録音時刻を維持できません"); return
            }
            guard audio.isReadyForMoreMediaData, audio.append(sample) else {
                self.finish("音声の書き込みに失敗しました"); return
            }
            self.lastAudio = t
            self.audioEnd = sample.duration.isNumeric && sample.duration > .zero ? t + sample.duration : nil
        }
    }
    private func write(_ source:SourceFrame,_ t:CMTime) {
        guard !ending, t.isNumeric else { return }
        if let end = deadline,t >= end {finish("指定時間に到達");return}
        let f = plan.format
        guard source.image.extent.size == CGSize(width:f.width,height:f.height) else {finish("入力解像度が変わりました");return}
        if let last,t <= last {drops += 1;return}
        guard writer.status == .writing else {finish("録画に失敗しました");return}
        guard video.isReadyForMoreMediaData else {drops += 1;return}
        if start == nil {writer.startSession(atSourceTime:t);start=t}
        var pixel:CVPixelBuffer?
        guard let pool = adaptor.pixelBufferPool,
              CVPixelBufferPoolCreatePixelBuffer(nil,pool,&pixel)==kCVReturnSuccess,let pixel else {
            finish("録画バッファを確保できません");return
        }
        context.render(source.adjusted(plan.range),to:pixel,bounds:source.image.extent,colorSpace:color)
        guard adaptor.append(pixel,withPresentationTime:t) else {finish("映像の書き込みに失敗しました");return}
        last=t
        lastWrite=Date()
    }
    func check() {
        queue.async {
            guard !self.ending else {return}
            if Date().timeIntervalSince(self.lastWrite)>6 {self.finish("映像入力または書き込みが停止しました");return}
            if self.audio != nil,let last = self.last,let first = self.start,
               (last-(self.lastAudio ?? first)).seconds > 3 {self.finish("音声入力が停止しました");return}
            do {
                guard try self.plan.available()>0 else {self.finish("空き容量が不足しています");return}
                let bytes = (try? self.url.resourceValues(forKeys:[.fileSizeKey]).fileSize) ?? 0
                self.report?(self.drops,Int64(bytes))
            } catch {self.finish("保存先にアクセスできません")}
        }
    }
    private func complete(_ text:String) {
        var message = text
        if audio != nil && lastAudio == nil {message += " • 音声なし（録音入力未受信）"}
        if (try? plan.available()) == nil || text.contains("保存先にアクセスできません") {
            message = message.replacingOccurrences(of:"保存完了",with:"録画停止") + " • 保存先にアクセスできません。ディスクの接続を確認してください。録画ファイルが正常に保存されていない可能性があります。"
        }
        completed?(message)
    }
    func stop(_ reason:String = "") {queue.async {self.finish(reason)}}
    private func finish(_ reason:String) {
        guard !ending else {return}
        ending=true
        guard writer.status == .writing,let last else {
            let error = writer.error?.localizedDescription ?? (reason.isEmpty ? "映像が届きませんでした" : reason)
            if writer.status == .writing {writer.cancelWriting()}
            complete("録画失敗 • "+error)
            return
        }
        let end = last+CMTime(seconds:1/plan.format.fps,preferredTimescale:60000)
        writer.endSession(atSourceTime:min(end,deadline ?? end))
        video.markAsFinished()
        audio?.markAsFinished()
        writer.finishWriting {
            let problem = self.writer.error?.localizedDescription ?? "保存できませんでした"
            let note = reason
            let info = [note,self.drops>0 ? "落ち \(self.drops)フレーム" : ""].filter{!$0.isEmpty}
            self.complete(self.writer.status == .completed ?
                ([(reason.isEmpty || reason == "指定時間に到達") && !(self.audio != nil && self.lastAudio == nil) ? "保存完了" : "部分保存",self.url.lastPathComponent]+info).joined(separator:" • ") : "録画失敗 • "+problem+(reason.isEmpty ? "" : " • "+reason))
        }
    }
}

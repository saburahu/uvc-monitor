import AVFoundation
import CoreImage

struct Problem: Error {
    let message:String
    init(_ s:String) { message=s }
}

// 800 stereo 48 kHz PCM samples per 60 Hz frame.
func sound(_ index:Int, hz:Double = 440) -> CMSampleBuffer {
    var desc: CMAudioFormatDescription?
    let format = AVAudioFormat(commonFormat:.pcmFormatInt16,sampleRate:48000,channels:2,interleaved:true)!
    precondition(CMAudioFormatDescriptionCreate(allocator:nil,asbd:format.streamDescription,
        layoutSize:0,layout:nil,magicCookieSize:0,magicCookie:nil,extensions:nil,formatDescriptionOut:&desc)==0)
    var block:CMBlockBuffer?
    precondition(CMBlockBufferCreateWithMemoryBlock(allocator:nil,memoryBlock:nil,blockLength:3200,
        blockAllocator:nil,customBlockSource:nil,offsetToData:0,dataLength:3200,flags:0,blockBufferOut:&block)==0)
    var values=[Int16]()
    for n in 0..<800 {
        let sample=Int16(8192*sin(Double(index*800+n)*2*Double.pi*hz/48000))
        values += [sample,sample]
    }
    precondition(values.withUnsafeBytes {CMBlockBufferReplaceDataBytes(with:$0.baseAddress!,blockBuffer:block!,
        offsetIntoDestination:0,dataLength:3200)}==0)
    var result:CMSampleBuffer?
    precondition(CMAudioSampleBufferCreateReadyWithPacketDescriptions(allocator:nil,dataBuffer:block!,
        formatDescription:desc!,sampleCount:800,presentationTimeStamp:CMTime(value:Int64(index+600),timescale:60),
        packetDescriptions:nil,sampleBufferOut:&result)==0)
    return result!
}

@main struct TestRecording {
    static func main() throws {
        let f=MovieFormat(width:1920,height:1080,fps:60)
        precondition(Quality.allCases.map{f.rate(.h264,$0)} == [24000000,12000000,6000000])
        precondition(Quality.allCases.map{f.rate(.hevc,$0)} == [15000000,8000000,4000000])
        let folder=URL(fileURLWithPath:CommandLine.arguments[1],isDirectory:true)
        let id=try MoviePlan.identity(folder)
        do {
            _ = try MoviePlan.capacity(folder,"wrong-volume/"+id)
            fatalError("accepted wrong volume")
        } catch is Problem { print("volume mismatch rejected") }
        var tested = 0
        for codec in MovieCodec.allCases {
            let hw=f.supports(codec,hardware:true)
            print(codec.rawValue,"hardware",hw)
            guard hw || (codec == .h264 && f.supports(codec,hardware:false)) else {continue}
            let plan=MoviePlan(format:f,codec:codec,quality:.standard,hardware:hw,audio:true,range:.auto,
                               folder:folder,destinationID:id)
            tested += 1
            if CommandLine.arguments.contains("--gaps") {
                for mode in ["missing","stop","resume"] {
                    try gapTest(plan,mode)
                }
                continue
            }
            let m=try Movie(plan)
            let done=DispatchSemaphore(value:0)
            m.completed = { text in print(text);done.signal() }
            let bounds=CGRect(x:0,y:0,width:f.width,height:f.height)
            let bg=CIImage(color:.blue).cropped(to:bounds)
            let silent=try Movie(plan)
            let stopped=DispatchSemaphore(value:0)
            silent.completed = { text in
                print(text)
                precondition(text.contains("音声なし") && text.contains("音声入力が停止") && !text.contains("保存完了"))
                stopped.signal()
            }
            silent.frame(SourceFrame(bg),.zero)
            Thread.sleep(forTimeInterval:0.15)
            silent.frame(SourceFrame(bg),CMTime(value:4,timescale:1))
            silent.check()
            precondition(stopped.wait(timeout:.now()+8) == .success)
            m.setLimit(1)
            m.setLimit(0)
            m.setLimit(3)
            let start=CACurrentMediaTime()
            for i in 0..<185 {
                let bar=CIImage(color:.yellow).cropped(to:CGRect(x:i*10,y:100,width:100,height:880))
                m.frame(SourceFrame(bar.composited(over:bg)),CMTime(value:Int64(i+600),timescale:60))
                m.samples(sound(i))
                if i%60==59 {m.check()}
                Thread.sleep(forTimeInterval:max(0,start+Double(i+1)/60-CACurrentMediaTime()))
            }

            precondition(done.wait(timeout:.now()+10) == .success)
            let asset=AVURLAsset(url:m.url)
            precondition(abs(asset.duration.seconds-3)<0.002)
            precondition(asset.tracks(withMediaType:.audio).count==1)
            let track=asset.tracks(withMediaType:.video)[0]
            precondition(track.naturalSize==bounds.size)
            let reader=try AVAssetReader(asset:asset)
            let output=AVAssetReaderTrackOutput(track:track,outputSettings:[kCVPixelBufferPixelFormatTypeKey as String:kCVPixelFormatType_32BGRA])
            reader.add(output)
            precondition(reader.startReading())
            var frames=0
            while output.copyNextSampleBuffer() != nil {frames+=1}
            print("decoded",frames,"duration",asset.duration.seconds)
            precondition(reader.status == .completed && frames>=170 && frames<=180)
        }
        precondition(tested > 0)
    }
}

func gapTest(_ plan:MoviePlan,_ mode:String) throws {
    let m = try Movie(plan)
    let done = DispatchSemaphore(value:0)
    var result = ""
    m.completed = { result = $0; done.signal() }
    let bounds = CGRect(x:0,y:0,width:1920,height:1080)
    let start = CACurrentMediaTime()
    for i in 0..<240 {
        let bar = CIImage(color:.yellow).cropped(to:CGRect(x:i*7,y:100,width:100,height:880))
        let image = bar.composited(over:CIImage(color:.blue).cropped(to:bounds))
        m.frame(SourceFrame(image),CMTime(value:Int64(i+600),timescale:60))
        if mode != "missing" && (i < 30 || (mode == "resume" && i >= 120)) {
            m.samples(sound(i,hz:i < 30 ? 480 : 900))
        }
        if i%60 == 59 {m.check()}
        Thread.sleep(forTimeInterval:max(0,start+Double(i+1)/60-CACurrentMediaTime()))
    }
    m.stop()
    precondition(done.wait(timeout:.now()+10) == .success)
    print(mode,result)
    let base = plan.folder.appendingPathComponent(plan.codec.rawValue+"-"+mode)
    try FileManager.default.moveItem(at:m.url,to:base.appendingPathExtension("mp4"))
    try result.write(to:base.appendingPathExtension("txt"),atomically:true,encoding:.utf8)
}

import AppKit
import MetalKit
import AVFoundation

func expected(_ n:Int,_ full:Bool)->Int {
    full ? n : min(255,max(0,Int((Double(n-16)*255/219).rounded())))
}
@MainActor func rangeChecks(_ m:Monitor,_ dir:URL) async {
    m.stop()
    try? await Task.sleep(nanoseconds:200_000_000)
    m.mode = rampName
    m.aspect = .original
    m.start()
    var notes = ""
    func record(_ line:String) {
        notes += line+"\n"
        try! notes.write(to:dir.appendingPathComponent("levels.txt"),atomically:true,encoding:.utf8)
    }
    func pause() async { try? await Task.sleep(nanoseconds:150_000_000) }
    await pause()
    guard let view = Surface.testing else {requireTest(false);return}
    view.autoResizeDrawable = false
    view.drawableSize = CGSize(width:1920,height:1080)
    let pipe = m.pipe!
    var pass = true
    for mode in [InputRange.auto,.limited,.full] {
        m.range = mode
        await pause()
        requireTest(m.pipe === pipe && view.mode == mode)
        var rendered = [Int]()
        view.inspect = { buffer,w,h in
            let b = buffer.contents().assumingMemoryBound(to:UInt8.self)
            func read(_ y:Int)->[Int] {
                (0..<w).map { Int(b[(y*w+$0)*4]) }
            }
            record("drawable \(w)x\(h)")
            rendered = read(h/4)+read(h*5/6)
        }
        view.draw()
        await pause()
        requireTest(rendered.count == 3840)
        let file = dir.appendingPathComponent(mode.rawValue+".png")
        m.notice = ""
        m.save(file)
        m.range = mode == .limited ? .full : .limited
        for _ in 0..<25 {await pause(); if m.notice.contains("保存完了") {break}}
        guard let png = NSBitmapImageRep(data:try! Data(contentsOf:file)), png.pixelsWide==1920,png.pixelsHigh==1080 else {requireTest(false);return}
        let saved = (0..<3840).map { i -> Int in
            var rgba = [Int](repeating:0,count:4)
            png.getPixel(&rgba,atX:i%1920,y:i<1920 ? 270:900)
            return rgba[0]
        }
        for (name,values) in [("Metal",rendered),("PNG",saved)] {
            let patches = (0..<16).map {values[$0*120+60]}
            let ramp = Array(values.suffix(1920))
            let error = (0..<1920).map {abs(ramp[$0]-expected($0*256/1920,mode != .limited))}.max()!
            record("\(mode) \(name) \(patches) ramp max error \(error)")
            if error>1 || ramp != ramp.sorted() || patches != steps.map({expected($0,mode != .limited)}) {pass=false}
        }
    }
    m.range = .auto
    requireTest(m.prefs.string(forKey:"inputRange")==InputRange.auto.rawValue)
    requireTest(pixelChecks(record))
    // A paced synthetic load tests the real notification and drawable path.
    m.range = .limited
    let source = pipe.frames.snapshot()!
    let start = CACurrentMediaTime()
    var baseline = 0
    for n in 0..<234 {
        let delay = start + Double(n)/60 - CACurrentMediaTime()
        if delay>0 {try? await Task.sleep(nanoseconds:UInt64(delay*1e9))}
        if n == 45 { baseline = view.submitted }
        pipe.frames.queue.async { pipe.frames.supply(source) }
    }
    record("Synthetic 60 Hz: Metal submissions \(view.submitted-baseline) over \(CACurrentMediaTime()-start-0.75)s")
    requireTest(view.submitted > baseline)
    m.range = .auto
    view.drawableSize = CGSize(width:256,height:32)
    for code in [kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange,kCVPixelFormatType_420YpCbCr8BiPlanarFullRange,kCVPixelFormatType_422YpCbCr8_yuvs,kCVPixelFormatType_422YpCbCr8,kCVPixelFormatType_32BGRA] {
        let input = SourceFrame(fixture(code,kCVImageBufferYCbCrMatrix_ITU_R_709_2))
        pipe.frames.queue.sync {pipe.frames.supply(input)}
        for mode in InputRange.allCases {
            m.range = mode
            await pause()
            let full = mode == .full || (mode == .auto && (code==kCVPixelFormatType_32BGRA || code==kCVPixelFormatType_420YpCbCr8BiPlanarFullRange))
            var error = 256
            view.inspect = { buffer,w,h in
                let b = buffer.contents().assumingMemoryBound(to:UInt8.self)
                if w==256 && h==32 {
                    error = (0..<256).map{abs(Int(b[$0*4])-expected($0,full))}.max()!
                }
            }
            view.draw()
            let file = dir.appendingPathComponent("fixture.png")
            try! Frames.save(input.adjusted(mode),to:file)
            let decoded = NSBitmapImageRep(data:try! Data(contentsOf:file))!
            var rgba = [Int](repeating:0,count:4)
            var pngError = 0
            for x in 0..<256 {
                decoded.getPixel(&rgba,atX:x,y:16)
                pngError = max(pngError,abs(rgba[0]-expected(x,full)))
            }
            record("\(fourCC(code)) \(mode) max error Metal \(error) PNG \(pngError)")
            if error>2 || pngError>2 {pass=false}
        }
    }
    m.range = .auto
    requireTest(pass)
}

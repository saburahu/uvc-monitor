import AVFoundation
import CoreImage

func fixture(_ code:OSType,_ matrix:CFString,_ chroma:UInt8=128)->CVPixelBuffer {
    var buffer:CVPixelBuffer?
    let width = 256
    let status = CVPixelBufferCreate(nil,width,32,code,[kCVPixelBufferIOSurfacePropertiesKey:[:] as NSDictionary] as CFDictionary,&buffer)
    precondition(status==0)
    let p = buffer!
    CVBufferSetAttachment(p,kCVImageBufferYCbCrMatrixKey,matrix,.shouldPropagate)
    CVBufferSetAttachment(p,kCVImageBufferColorPrimariesKey,kCVImageBufferColorPrimaries_ITU_R_709_2,.shouldPropagate)
    CVBufferSetAttachment(p,kCVImageBufferTransferFunctionKey,kCVImageBufferTransferFunction_sRGB,.shouldPropagate)
    CVPixelBufferLockBaseAddress(p,[])
    defer {CVPixelBufferUnlockBaseAddress(p,[])}
    if CVPixelBufferIsPlanar(p) {
        for plane in 0...1 {
            for y in 0..<CVPixelBufferGetHeightOfPlane(p,plane) {
                let row = CVPixelBufferGetBaseAddressOfPlane(p,plane)!.advanced(by:y*CVPixelBufferGetBytesPerRowOfPlane(p,plane)).assumingMemoryBound(to:UInt8.self)
                for x in 0..<width {row[x] = plane == 0 ? UInt8(x) : (x%2==0 ? 128:chroma)}
            }
        }
    } else {
        for y in 0..<32 {
            let row = CVPixelBufferGetBaseAddress(p)!.advanced(by:y*CVPixelBufferGetBytesPerRow(p)).assumingMemoryBound(to:UInt8.self)
            for x in 0..<width {
                if code == kCVPixelFormatType_32BGRA {
                    for c in 0...3 {row[4*x+c] = c == 3 ? 255:UInt8(x)}
                } else {
                    let i = code == kCVPixelFormatType_422YpCbCr8 ? 1:0
                    row[x*2+i] = UInt8(x)
                    row[x*2+1-i] = x%2==0 ? 128:chroma
                }
            }
        }
    }
    return p
}

func pixelChecks(_ record:(String)->Void)->Bool {
    let context = CIContext(options:renderOptions)
    var ok = true
    for code in [kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange,kCVPixelFormatType_420YpCbCr8BiPlanarFullRange,kCVPixelFormatType_422YpCbCr8_yuvs,kCVPixelFormatType_422YpCbCr8,kCVPixelFormatType_32BGRA] {
        for matrix in [kCVImageBufferYCbCrMatrix_ITU_R_601_4,kCVImageBufferYCbCrMatrix_ITU_R_709_2] {
            let source = SourceFrame(fixture(code,matrix))
            func render(_ image:CIImage)->[UInt8] {
                var bytes = [UInt8](repeating:0,count:1024)
                context.render(image,toBitmap:&bytes,rowBytes:1024,bounds:CGRect(x:0,y:0,width:256,height:1),format:.RGBA8,colorSpace:srgb)
                return bytes
            }
            if code != kCVPixelFormatType_32BGRA {
                let color = SourceFrame(fixture(code,matrix,160))
                let factor = matrix == kCVImageBufferYCbCrMatrix_ITU_R_709_2 ? 1.5748 : 1.402
                for mode in [InputRange.full,.limited] {
                    let red = Int(render(color.adjusted(mode))[4*128])
                    let target = mode == .full ? 128+factor*32 : (112.0*255/219)+(factor*32*255/224)
                    record("\(fourCC(code)) \(matrix) \(mode) Cr160 red \(red) expected \(Int(target.rounded()))")
                    if abs(Double(red)-target)>2 {ok=false}
                }
            }
            for mode in InputRange.allCases {
                let values = render(source.adjusted(mode))
                let full = mode == .full || (mode == .auto && (code==kCVPixelFormatType_32BGRA || code==kCVPixelFormatType_420YpCbCr8BiPlanarFullRange))
                let mx = (0..<256).map {abs(Int(values[4*$0])-expected($0,full))}.max()!
                if mx>2 {ok=false}
                record("\(fourCC(code)) \(matrix) \(source.label(mode)) \(steps.map{values[4*$0]}) max \(mx)")
            }
        }
    }
    return ok
}

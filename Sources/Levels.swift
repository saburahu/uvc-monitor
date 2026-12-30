import AVFoundation
import CoreImage

enum InputRange:String,CaseIterable {
    case auto = "自動", full = "フル（0～255）", limited = "リミテッド（16～235）"
}
let steps = [0,8,15,16,17,24,32,64,128,192,224,234,235,236,247,255]
let barsName = "カラーバー", rampName = "黒・白の階調"
let srgb = CGColorSpace(name:CGColorSpace.sRGB)!
let working = CGColorSpace(name:CGColorSpace.extendedSRGB)!
let renderOptions:[CIContextOption:Any] = [.workingColorSpace:working,.cacheIntermediates:false]

struct SourceFrame {
    let image:CIImage
    let full:Bool
    let known:Bool
    // Y' coefficients for undoing the range scaling already done by Core Image.
    let weights:[CGFloat]?
    let sourceColor:CGColorSpace?
    init(_ image:CIImage) {
        self.image=image; full=true; known=true; weights=nil; sourceColor=nil
    }
    init(_ pixel:CVPixelBuffer, description:CMFormatDescription? = nil) {
        let code = CVPixelBufferGetPixelFormatType(pixel)
        let raw = CIImage(cvPixelBuffer:pixel)
        sourceColor = raw.colorSpace
        let info = description.flatMap { CMFormatDescriptionGetExtension($0,extensionKey:kCMFormatDescriptionExtension_FullRangeVideo) as? Bool }
        let yuv = CVPixelFormatDescriptionCreateWithPixelFormatType(nil,code)
            .map { ($0 as NSDictionary)[kCVPixelFormatContainsYCbCr] as? Bool } ?? nil
        switch code {
        case kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange: full=false; known=true
        case kCVPixelFormatType_420YpCbCr8BiPlanarFullRange: full=true; known=true
        case kCVPixelFormatType_32BGRA: full=true; known=false
        default: full = info ?? (yuv != true); known = info != nil
        }
        image = raw
        let matrix = CVBufferCopyAttachment(pixel,kCVImageBufferYCbCrMatrixKey,nil) as? String
        if yuv == true {
            switch matrix ?? "" {
            case "ITU_R_709_2": weights=[0.2126,0.7152,0.0722]
            case "ITU_R_2020": weights=[0.2627,0.678,0.0593]
            default: weights=[0.299,0.587,0.114]
            }
        } else { weights=nil }
    }
    func label(_ mode:InputRange)->String {
        let isFull = mode == .auto ? full : mode == .full
        return (isFull ? "フル" : "リミテッド")+"（"+(mode == .auto ? (known ? "形式情報":"推定") : "手動")+"）"
    }
    func adjusted(_ mode:InputRange)->CIImage {
        let targetFull = mode == .auto ? full : mode == .full
        // RGB is already decoded. Only override its interpretation on explicit request.
        let decodedFull = weights == nil || image.pixelBuffer.map(CVPixelBufferGetPixelFormatType) == kCVPixelFormatType_420YpCbCr8BiPlanarFullRange
        guard targetFull != decodedFull else {return image}
        let scaleY:CGFloat = decodedFull ? 255.0/219 : 219.0/255
        let scaleC:CGFloat = weights == nil ? scaleY : (decodedFull ? 255.0/224 : 224.0/255)
        let offset:CGFloat = decodedFull ? -16.0/219 : 16.0/255
        let w = weights ?? [0,0,0]
        func row(_ channel:Int)->CIVector {
            var a = w.map { $0*(scaleY-scaleC) }
            a[channel] += scaleC
            return CIVector(x:a[0],y:a[1],z:a[2],w:0)
        }
        let input = image.pixelBuffer.map { CIImage(cvPixelBuffer:$0,options:[.colorSpace:NSNull()]) } ?? image
        let result = input.applyingFilter("CIColorMatrix",parameters:[
            "inputRVector":row(0),"inputGVector":row(1),"inputBVector":row(2),
            "inputBiasVector":CIVector(x:offset,y:offset,z:offset,w:0)])
        if let space = sourceColor, space.model == .rgb {
            return result.matchedToWorkingSpace(from:space) ?? result
        }
        return result
    }
}

import AVFoundation
import SwiftUI
import MetalKit
import CoreImage

final class Surface:MTKView {
    let frames:Frames
    let renderer:CIContext
    let commands:MTLCommandQueue
    var aspect = DisplayAspect.original
    var mode = InputRange.auto
    static weak var testing:Surface?
    var submitted = 0
    var inspect:((MTLBuffer,Int,Int)->Void)?
    init(_ frames:Frames, device:MTLDevice) {
        self.frames = frames
        renderer = CIContext(mtlDevice:device,options:renderOptions)
        commands = device.makeCommandQueue()!
        super.init(frame:.zero,device:device)
        framebufferOnly = false
        isPaused = true
        enableSetNeedsDisplay = true
        colorspace = srgb
        (layer as? CAMetalLayer)?.maximumDrawableCount = 2
        if testPath != nil { Self.testing = self }
        frames.queue.sync {
            frames.redraw = { [weak self] in self?.needsDisplay = true }
        }
    }
    required init(coder:NSCoder) { fatalError() }
    override func draw(_ dirtyRect:NSRect) {
        guard let frame = frames.snapshot(), let drawable = currentDrawable,
              let command = commands.makeCommandBuffer() else { return }
        let image = frame.adjusted(mode)
        let bounds = CGRect(origin:.zero,size:drawableSize)
        let fit = AVMakeRect(aspectRatio:aspect.ratio.map {CGSize(width:$0,height:1)} ?? image.extent.size,insideRect:bounds)
        let pixels = image.transformed(by:CGAffineTransform(a:fit.width/image.extent.width,b:0,c:0,d:fit.height/image.extent.height,tx:fit.minX,ty:fit.minY))
            .composited(over:CIImage(color:.black).cropped(to:bounds))
        renderer.render(pixels,to:drawable.texture,commandBuffer:command,bounds:bounds,colorSpace:srgb)
        if testPath != nil { submitted += 1 }
        if let inspect {
            self.inspect = nil
            let w = drawable.texture.width, h = drawable.texture.height
            let buffer = device!.makeBuffer(length:w*h*4,options:.storageModeShared)!
            let blit = command.makeBlitCommandEncoder()!
            blit.copy(from:drawable.texture,sourceSlice:0,sourceLevel:0,sourceOrigin:MTLOrigin(),
                      sourceSize:MTLSize(width:w,height:h,depth:1),to:buffer,destinationOffset:0,
                      destinationBytesPerRow:w*4,destinationBytesPerImage:w*h*4)
            blit.endEncoding()
            command.present(drawable)
            command.commit()
            command.waitUntilCompleted()
            inspect(buffer,w,h)
        } else {
            command.present(drawable)
            command.commit()
        }
    }
}
struct Preview:NSViewRepresentable {
    let frames:Frames
    let aspect:DisplayAspect
    let mode:InputRange
    func makeNSView(context:Context)->Surface { Surface(frames,device:MTLCreateSystemDefaultDevice()!) }
    func updateNSView(_ view:Surface,context:Context) {
        view.aspect = aspect
        view.mode = mode
        view.needsDisplay = true
    }
}

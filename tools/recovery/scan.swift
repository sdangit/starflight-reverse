import Foundation
import PDFKit
import Vision

let args = CommandLine.arguments
guard args.count == 3, let pdf = PDFDocument(url: URL(fileURLWithPath: args[1])) else { fatalError("scan input.pdf output-directory") }
for i in 0..<pdf.pageCount {
    try autoreleasepool {
        let prefix = args[2] + String(format:"/%03d",i+1)
        if let page = ProcessInfo.processInfo.environment["PREVIEW"], page != String(i+1) { return }
        if FileManager.default.fileExists(atPath: prefix + ".json") && ProcessInfo.processInfo.environment["PREVIEW"] == nil { return }
        let page = pdf.page(at:i)!
        let size = page.bounds(for:.mediaBox)
        let listing = args[1].contains("SOURCE-11-05-85")
        let scale = 2200 / max(size.width,size.height)
        let sx = listing ? scale * 1.5 : scale
        let ctx = CGContext(data:nil,width:Int(size.width*sx),height:Int(size.height*scale),
                            bitsPerComponent:8,bytesPerRow:0,space:CGColorSpaceCreateDeviceGray(),
                            bitmapInfo:CGImageAlphaInfo.none.rawValue)!
        ctx.scaleBy(x:sx,y:scale)
        ctx.setFillColor(gray:1,alpha:1)
        ctx.fill(size)
        page.draw(with:.mediaBox,to:ctx)
        let image = ctx.makeImage()!
        if ProcessInfo.processInfo.environment["PREVIEW"] != nil {
            try NSBitmapImageRep(cgImage:image).representation(using:.png, properties:[:])!.write(to:URL(fileURLWithPath:prefix+".png"))
            exit(0)
        }
        let req = VNRecognizeTextRequest()
        req.recognitionLevel = .accurate
        req.usesLanguageCorrection = false
        req.recognitionLanguages = ["en-US"]
        var rows = [[Any]]()
        // The November printouts normally have two columns of three screens.
        // Split the columns to keep neighboring code from joining one line.
        let count = listing && !args[1].contains("FileIndex") ? 2 : 1
        for col in 0..<count {
            let w = image.width / count
            let rect = CGRect(x:col*w,y:0,width:w,height:image.height)
            try VNImageRequestHandler(cgImage:image.cropping(to:rect)!).perform([req])
            for observation in req.results ?? [] {
                guard let t = observation.topCandidates(1).first else { continue }
                let b = observation.boundingBox
                rows.append([b.minX,1-b.maxY,b.width,b.height,t.confidence,t.string,col])
            }
        }
        try JSONSerialization.data(withJSONObject:rows).write(to:URL(fileURLWithPath:prefix+".json"), options:.atomic)
    }
}

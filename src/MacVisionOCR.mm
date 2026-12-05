#include "MacVisionOCR.h"

#import <Cocoa/Cocoa.h>
#import <Vision/Vision.h>
#import <QuartzCore/QuartzCore.h>
#import <CoreGraphics/CoreGraphics.h>

namespace
{
juce::Image cgImageToJuceImage(CGImageRef cgImage)
{
    if (cgImage == nullptr)
        return {};

    const size_t width = CGImageGetWidth(cgImage);
    const size_t height = CGImageGetHeight(cgImage);
    if (width == 0 || height == 0)
        return {};

    juce::Image img(juce::Image::ARGB, (int)width, (int)height, true);
    juce::Image::BitmapData bmp(img, juce::Image::BitmapData::writeOnly);

    CGColorSpaceRef colorSpace = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(
        bmp.data,
        width,
        height,
        8,
        bmp.lineStride,
        colorSpace,
        kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Host);

    if (ctx != nullptr)
    {
        CGContextDrawImage(ctx, CGRectMake(0, 0, (CGFloat)width, (CGFloat)height), cgImage);
        CGContextRelease(ctx);
    }
    CGColorSpaceRelease(colorSpace);
    return img;
}

CGImageRef createCGImageFromJuceImage(const juce::Image& juceImg)
{
    if (!juceImg.isValid())
        return nullptr;

    juce::Image argbImg = juceImg.convertedToFormat(juce::Image::ARGB);
    juce::Image::BitmapData bmp(argbImg, juce::Image::BitmapData::readOnly);

    CGColorSpaceRef colorSpace = CGColorSpaceCreateDeviceRGB();
    CGContextRef ctx = CGBitmapContextCreate(
        bmp.data,
        (size_t)bmp.width,
        (size_t)bmp.height,
        8,
        (size_t)bmp.lineStride,
        colorSpace,
        kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Host);

    CGImageRef result = nullptr;
    if (ctx != nullptr)
    {
        result = CGBitmapContextCreateImage(ctx);
        CGContextRelease(ctx);
    }
    CGColorSpaceRelease(colorSpace);
    return result;
}

CGImageRef captureWindowRegionCGImage(juce::Component& targetComponent, juce::Rectangle<int> cropArea)
{
    if (cropArea.isEmpty())
        cropArea = targetComponent.getLocalBounds();
    else
        cropArea = cropArea.getIntersection(targetComponent.getLocalBounds());

    if (cropArea.isEmpty())
        return nullptr;

    auto* topComp = targetComponent.getTopLevelComponent();
    if (topComp == nullptr)
        return nullptr;

    void* handle = topComp->getWindowHandle();
    if (handle == nullptr)
        return nullptr;

    NSView* rootView = (__bridge NSView*)handle;
    NSWindow* nsWindow = [rootView window];
    if (nsWindow == nil)
        return nullptr;

    auto rectInTop = topComp->getLocalArea(&targetComponent, cropArea);

    // Convert from top-down component coordinates inside rootView to NSView coordinates
    NSRect rootBounds = [rootView bounds];
    NSRect viewRect;
    if ([rootView isFlipped])
    {
        viewRect = NSMakeRect(rectInTop.getX(),
                              rectInTop.getY(),
                              rectInTop.getWidth(),
                              rectInTop.getHeight());
    }
    else
    {
        viewRect = NSMakeRect(rectInTop.getX(),
                              rootBounds.size.height - (rectInTop.getY() + rectInTop.getHeight()),
                              rectInTop.getWidth(),
                              rectInTop.getHeight());
    }

    NSRect windowRect = [rootView convertRect:viewRect toView:nil];
    NSRect appKitScreenRect = [nsWindow convertRectToScreen:windowRect];

    NSScreen* primaryScreen = [[NSScreen screens] firstObject];
    CGFloat primaryHeight = primaryScreen ? [primaryScreen frame].size.height : CGMainDisplayID();

    CGRect quartzScreenRect = CGRectMake(
        appKitScreenRect.origin.x,
        primaryHeight - (appKitScreenRect.origin.y + appKitScreenRect.size.height),
        appKitScreenRect.size.width,
        appKitScreenRect.size.height);

    CGWindowID windowID = (CGWindowID)[nsWindow windowNumber];
    if (windowID != kCGNullWindowID)
    {
        #pragma clang diagnostic push
        #pragma clang diagnostic ignored "-Wdeprecated-declarations"
        CGImageRef winImg = CGWindowListCreateImage(
            quartzScreenRect,
            kCGWindowListOptionIncludingWindow,
            windowID,
            kCGWindowImageBoundsIgnoreFraming);
        #pragma clang diagnostic pop

        if (winImg != nullptr && CGImageGetWidth(winImg) > 1 && CGImageGetHeight(winImg) > 1)
            return winImg;

        if (winImg != nullptr)
            CGImageRelease(winImg);
    }

    // Fallback 1: cacheDisplayInRect on rootView
    NSBitmapImageRep* rep = [rootView bitmapImageRepForCachingDisplayInRect:viewRect];
    if (rep != nil)
    {
        [rootView cacheDisplayInRect:viewRect toBitmapImageRep:rep];
        CGImageRef repImg = [rep CGImage];
        if (repImg != nullptr)
            return CGImageRetain(repImg);
    }

    // Fallback 2: JUCE component snapshot
    juce::Image snap = targetComponent.createComponentSnapshot(cropArea);
    return createCGImageFromJuceImage(snap);
}
} // namespace

juce::Image MacVisionOCR::captureComponentImage(juce::Component& targetComponent,
                                                juce::Rectangle<int> cropAreaInComponent)
{
    @autoreleasepool
    {
        CGImageRef cgImg = captureWindowRegionCGImage(targetComponent, cropAreaInComponent);
        if (cgImg == nullptr)
            return {};

        juce::Image out = cgImageToJuceImage(cgImg);
        CGImageRelease(cgImg);
        return out;
    }
}

OCRResult MacVisionOCR::recognizeTextInComponent(juce::Component& targetComponent,
                                                 juce::Rectangle<int> cropAreaInComponent)
{
    OCRResult result;

    @autoreleasepool
    {
        CGImageRef cgImg = captureWindowRegionCGImage(targetComponent, cropAreaInComponent);
        if (cgImg == nullptr)
        {
            result.errorMessage = "Could not capture image from plugin window.";
            return result;
        }

        result.capturedPreview = cgImageToJuceImage(cgImg);

        __block NSMutableArray<NSString*>* lines = [NSMutableArray array];
        __block NSString* visionErrStr = nil;

        VNRecognizeTextRequest* request = [[VNRecognizeTextRequest alloc]
            initWithCompletionHandler:^(VNRequest* _Nonnull req, NSError* _Nullable error) {
                if (error != nil)
                {
                    visionErrStr = [error localizedDescription];
                    return;
                }

                for (VNRecognizedTextObservation* obs in req.results)
                {
                    VNRecognizedText* topCandidate = [[obs topCandidates:1] firstObject];
                    if (topCandidate != nil && topCandidate.string.length > 0)
                        [lines addObject:topCandidate.string];
                }
            }];

        request.recognitionLevel = VNRequestTextRecognitionLevelAccurate;
        request.usesLanguageCorrection = NO; // Keep synth/effect preset codes intact

        NSError* handlerError = nil;
        VNImageRequestHandler* handler = [[VNImageRequestHandler alloc] initWithCGImage:cgImg options:@{}];
        BOOL ok = [handler performRequests:@[ request ] error:&handlerError];
        CGImageRelease(cgImg);

        if (!ok || handlerError != nil)
        {
            result.errorMessage = handlerError ? juce::String::fromUTF8([[handlerError localizedDescription] UTF8String])
                                               : "Vision OCR request failed.";
            return result;
        }

        if (visionErrStr != nil)
        {
            result.errorMessage = juce::String::fromUTF8([visionErrStr UTF8String]);
            return result;
        }

        NSString* joined = [lines componentsJoinedByString:@" "];
        result.recognizedText = juce::String::fromUTF8([joined UTF8String]).trim();
        result.success = result.recognizedText.isNotEmpty();
        if (!result.success)
            result.errorMessage = "No text detected in the selected OCR region.";

        return result;
    }
}

bool MacVisionOCR::simulateClickInComponent(juce::Component& targetComponent,
                                            juce::Point<int> localPoint)
{
    @autoreleasepool
    {
        auto* topComp = targetComponent.getTopLevelComponent();
        if (topComp == nullptr)
            return false;

        void* handle = topComp->getWindowHandle();
        if (handle == nullptr)
            return false;

        NSView* rootView = (__bridge NSView*)handle;
        NSWindow* nsWindow = [rootView window];
        if (nsWindow == nil)
            return false;

        auto ptInTop = topComp->getLocalPoint(&targetComponent, localPoint);
        NSRect rootBounds = [rootView bounds];

        NSPoint viewPt;
        if ([rootView isFlipped])
            viewPt = NSMakePoint(ptInTop.x, ptInTop.y);
        else
            viewPt = NSMakePoint(ptInTop.x, rootBounds.size.height - ptInTop.y);

        NSPoint windowPt = [rootView convertPoint:viewPt toView:nil];

        // Bring window forward slightly so plugins that check key status respond properly
        if (![nsWindow isKeyWindow])
            [nsWindow makeKeyAndOrderFront:nil];

        // Also warp cursor position so plugins that poll global [NSEvent mouseLocation] see the right point
        NSRect screenRect = [nsWindow convertRectToScreen:NSMakeRect(windowPt.x, windowPt.y, 1, 1)];
        NSScreen* primaryScreen = [[NSScreen screens] firstObject];
        if (primaryScreen != nil)
        {
            CGFloat primaryHeight = [primaryScreen frame].size.height;
            CGPoint quartzPt = CGPointMake(screenRect.origin.x, primaryHeight - screenRect.origin.y);
            CGWarpMouseCursorPosition(quartzPt);
            CGAssociateMouseAndMouseCursorPosition( true );
        }

        NSTimeInterval now = [[NSProcessInfo processInfo] systemUptime];
        NSInteger winNum = [nsWindow windowNumber];

        NSEvent* downEvent = [NSEvent mouseEventWithType:NSEventTypeLeftMouseDown
                                                location:windowPt
                                           modifierFlags:0
                                               timestamp:now
                                            windowNumber:winNum
                                                 context:nil
                                             eventNumber:0
                                              clickCount:1
                                                pressure:1.0f];

        NSEvent* upEvent = [NSEvent mouseEventWithType:NSEventTypeLeftMouseUp
                                              location:windowPt
                                         modifierFlags:0
                                             timestamp:now + 0.02
                                          windowNumber:winNum
                                               context:nil
                                           eventNumber:0
                                            clickCount:1
                                              pressure:0.0f];

        if (downEvent != nil && upEvent != nil)
        {
            [nsWindow sendEvent:downEvent];
            [nsWindow sendEvent:upEvent];
            return true;
        }

        return false;
    }
}

#include "PluginWindowOverlay.h"

#import <Cocoa/Cocoa.h>

@interface PresetHostOverlayWindow : NSWindow
@end

@implementation PresetHostOverlayWindow
- (BOOL)canBecomeKeyWindow { return YES; }
- (BOOL)canBecomeMainWindow { return NO; }
@end

@interface PresetHostOverlayView : NSView
@property (nonatomic, assign) NSInteger overlayMode; // 0 = Preset OCR, 1 = Tag OCR, 2 = Click Point
@property (nonatomic, assign) NSRect existingOCRRect;
@property (nonatomic, assign) NSRect existingTagOCRRect;
@property (nonatomic, assign) NSPoint existingClickPt;
@property (nonatomic, assign) BOOL isDragging;
@property (nonatomic, assign) NSPoint dragStart;
@property (nonatomic, assign) NSPoint dragCurrent;
@property (nonatomic, assign) NSPoint hoverPt;
@property (nonatomic, copy) void (^onRegionDone)(juce::Rectangle<int>);
@property (nonatomic, copy) void (^onPointDone)(juce::Point<int>);
@property (nonatomic, copy) void (^onCancel)(void);
@end

@implementation PresetHostOverlayView

- (BOOL)isFlipped
{
    return YES; // Top-left origin matching JUCE Component coordinates
}

- (BOOL)acceptsFirstResponder
{
    return YES;
}

- (BOOL)acceptsFirstMouse:(NSEvent*)event
{
    (void)event;
    return YES;
}

- (void)updateTrackingAreas
{
    [super updateTrackingAreas];
    for (NSTrackingArea* area in [self trackingAreas])
        [self removeTrackingArea:area];

    NSTrackingArea* area = [[NSTrackingArea alloc]
        initWithRect:[self bounds]
             options:NSTrackingMouseMoved | NSTrackingActiveAlways | NSTrackingInVisibleRect
               owner:self
            userInfo:nil];
    [self addTrackingArea:area];
}

- (void)keyDown:(NSEvent*)event
{
    if ([event keyCode] == 53) // Escape key
    {
        if (self.onCancel)
            self.onCancel();
    }
}

- (void)mouseMoved:(NSEvent*)event
{
    self.hoverPt = [self convertPoint:[event locationInWindow] fromView:nil];
    [self setNeedsDisplay:YES];
}

- (void)mouseDown:(NSEvent*)event
{
    NSPoint pt = [self convertPoint:[event locationInWindow] fromView:nil];
    if (self.overlayMode == 2) // Click point mode
    {
        if (self.onPointDone)
            self.onPointDone(juce::Point<int>((int)std::round(pt.x), (int)std::round(pt.y)));
        return;
    }

    self.isDragging = YES;
    self.dragStart = pt;
    self.dragCurrent = pt;
    [self setNeedsDisplay:YES];
}

- (void)mouseDragged:(NSEvent*)event
{
    if (self.overlayMode != 2 && self.isDragging)
    {
        self.dragCurrent = [self convertPoint:[event locationInWindow] fromView:nil];
        [self setNeedsDisplay:YES];
    }
}

- (void)mouseUp:(NSEvent*)event
{
    if (self.overlayMode != 2 && self.isDragging)
    {
        self.dragCurrent = [self convertPoint:[event locationInWindow] fromView:nil];
        self.isDragging = NO;

        CGFloat x1 = std::min(self.dragStart.x, self.dragCurrent.x);
        CGFloat y1 = std::min(self.dragStart.y, self.dragCurrent.y);
        CGFloat w  = std::abs(self.dragCurrent.x - self.dragStart.x);
        CGFloat h  = std::abs(self.dragCurrent.y - self.dragStart.y);

        if (w >= 6.0 && h >= 6.0)
        {
            if (self.onRegionDone)
                self.onRegionDone(juce::Rectangle<int>((int)std::round(x1),
                                                       (int)std::round(y1),
                                                       (int)std::round(w),
                                                       (int)std::round(h)));
        }
        else if (self.onCancel)
        {
            self.onCancel();
        }
    }
}

- (void)drawRect:(NSRect)dirtyRect
{
    (void)dirtyRect;
    NSRect bounds = [self bounds];

    // Subtle dark backdrop so user knows overlay is active
    [[NSColor colorWithCalibratedRed:0.05 green:0.08 blue:0.14 alpha:0.32] setFill];
    NSRectFillUsingOperation(bounds, NSCompositingOperationSourceOver);

    NSDictionary* labelAttrs = @{
        NSFontAttributeName: [NSFont boldSystemFontOfSize:10.0],
        NSForegroundColorAttributeName: [NSColor whiteColor]
    };

    // Draw existing Preset Name OCR rect in dashed cyan
    if (self.existingOCRRect.size.width > 2 && self.existingOCRRect.size.height > 2)
    {
        NSBezierPath* existingPath = [NSBezierPath bezierPathWithRect:self.existingOCRRect];
        CGFloat dash[2] = { 4.0, 3.0 };
        [existingPath setLineDash:dash count:2 phase:0];
        [existingPath setLineWidth:1.5];
        [[NSColor colorWithCalibratedRed:0.2 green:0.8 blue:1.0 alpha:0.85] setStroke];
        [existingPath stroke];

        [@"Preset OCR" drawAtPoint:NSMakePoint(self.existingOCRRect.origin.x + 3,
                                               std::max(0.0, self.existingOCRRect.origin.y - 13))
                    withAttributes:labelAttrs];
    }

    // Draw existing Tag/Library OCR rect in dashed amber
    if (self.existingTagOCRRect.size.width > 2 && self.existingTagOCRRect.size.height > 2)
    {
        NSBezierPath* tagPath = [NSBezierPath bezierPathWithRect:self.existingTagOCRRect];
        CGFloat dash[2] = { 4.0, 3.0 };
        [tagPath setLineDash:dash count:2 phase:0];
        [tagPath setLineWidth:1.5];
        [[NSColor colorWithCalibratedRed:1.0 green:0.75 blue:0.1 alpha:0.85] setStroke];
        [tagPath stroke];

        [@"Tag OCR" drawAtPoint:NSMakePoint(self.existingTagOCRRect.origin.x + 3,
                                            std::max(0.0, self.existingTagOCRRect.origin.y - 13))
                 withAttributes:labelAttrs];
    }

    // Draw existing Next Click Point in orange
    if (self.existingClickPt.x > 0 && self.existingClickPt.y > 0)
    {
        NSRect dotRect = NSMakeRect(self.existingClickPt.x - 5, self.existingClickPt.y - 5, 10, 10);
        [[NSColor colorWithCalibratedRed:1.0 green:0.55 blue:0.1 alpha:0.85] setFill];
        [[NSBezierPath bezierPathWithOvalInRect:dotRect] fill];
    }

    if (self.overlayMode == 2) // Point mode
    {
        // Draw crosshair at hoverPt
        [[NSColor colorWithCalibratedRed:1.0 green:0.35 blue:0.2 alpha:0.95] setStroke];
        NSBezierPath* cross = [NSBezierPath bezierPath];
        [cross setLineWidth:1.5];
        [cross moveToPoint:NSMakePoint(self.hoverPt.x - 16, self.hoverPt.y)];
        [cross lineToPoint:NSMakePoint(self.hoverPt.x + 16, self.hoverPt.y)];
        [cross moveToPoint:NSMakePoint(self.hoverPt.x, self.hoverPt.y - 16)];
        [cross lineToPoint:NSMakePoint(self.hoverPt.x, self.hoverPt.y + 16)];
        [cross stroke];

        NSRect ring = NSMakeRect(self.hoverPt.x - 7, self.hoverPt.y - 7, 14, 14);
        [[NSBezierPath bezierPathWithOvalInRect:ring] stroke];
    }
    else if (self.isDragging)
    {
        CGFloat x1 = std::min(self.dragStart.x, self.dragCurrent.x);
        CGFloat y1 = std::min(self.dragStart.y, self.dragCurrent.y);
        CGFloat w  = std::abs(self.dragCurrent.x - self.dragStart.x);
        CGFloat h  = std::abs(self.dragCurrent.y - self.dragStart.y);
        NSRect sel = NSMakeRect(x1, y1, w, h);

        if (self.overlayMode == 1) // Tag mode: Amber
        {
            [[NSColor colorWithCalibratedRed:1.0 green:0.75 blue:0.1 alpha:0.20] setFill];
            NSRectFillUsingOperation(sel, NSCompositingOperationSourceOver);

            [[NSColor colorWithCalibratedRed:1.0 green:0.80 blue:0.15 alpha:1.0] setStroke];
        }
        else // Preset mode: Cyan
        {
            [[NSColor colorWithCalibratedRed:0.0 green:0.85 blue:1.0 alpha:0.20] setFill];
            NSRectFillUsingOperation(sel, NSCompositingOperationSourceOver);

            [[NSColor colorWithCalibratedRed:0.0 green:0.90 blue:1.0 alpha:1.0] setStroke];
        }

        NSBezierPath* box = [NSBezierPath bezierPathWithRect:sel];
        [box setLineWidth:2.0];
        [box stroke];
    }

    // BOTTOM instruction banner (positioned at the bottom so it never covers preset names at the top!)
    NSString* bannerText = nil;
    if (self.overlayMode == 2)
        bannerText = @"Click 'Next Preset' button  •  Press ESC to cancel";
    else if (self.overlayMode == 1)
        bannerText = @"Drag box over Tag / Library  •  Press ESC to cancel";
    else
        bannerText = @"Drag box over Preset Name  •  Press ESC to cancel";

    NSDictionary* attrs = @{
        NSFontAttributeName: [NSFont boldSystemFontOfSize:12.5],
        NSForegroundColorAttributeName: [NSColor whiteColor]
    };
    NSSize textSize = [bannerText sizeWithAttributes:attrs];
    const CGFloat maxW = std::max(100.0, bounds.size.width - 20.0);
    const CGFloat pillW = std::min((CGFloat)(textSize.width + 26.0), maxW);
    const CGFloat pillH = 28;
    const CGFloat pillX = std::max((CGFloat)10.0, (bounds.size.width - pillW) * 0.5f);
    const CGFloat pillY = std::max((CGFloat)8.0, bounds.size.height - pillH - 12.0f);

    NSRect pillRect = NSMakeRect(pillX, pillY, pillW, pillH);
    [[NSColor colorWithCalibratedRed:0.08 green:0.10 blue:0.15 alpha:0.94] setFill];
    [[NSBezierPath bezierPathWithRoundedRect:pillRect xRadius:6 yRadius:6] fill];

    [[NSColor colorWithCalibratedRed:0.25 green:0.75 blue:1.0 alpha:0.9] setStroke];
    [[NSBezierPath bezierPathWithRoundedRect:pillRect xRadius:6 yRadius:6] stroke];

    [bannerText drawAtPoint:NSMakePoint(pillRect.origin.x + 13, pillRect.origin.y + 6)
             withAttributes:attrs];
}

@end

struct PluginWindowOverlay::Impl
{
    PresetHostOverlayWindow* overlayWindow = nil;
    NSWindow* parentWindow = nil;

    void closeOverlay()
    {
        if (overlayWindow != nil)
        {
            if (parentWindow != nil)
                [parentWindow removeChildWindow:overlayWindow];
            [overlayWindow orderOut:nil];
            overlayWindow = nil;
            parentWindow = nil;
        }
    }

    void showOverlay(juce::Component& targetComponent,
                     int mode, // 0 = Preset, 1 = Tag, 2 = Click
                     juce::Rectangle<int> currentRegion,
                     juce::Rectangle<int> currentTagRegion,
                     juce::Point<int> currentClickPoint,
                     std::function<void(juce::Rectangle<int>)> onRegionPicked,
                     std::function<void(juce::Point<int>)> onPointPicked)
    {
        closeOverlay();

        auto* topComp = targetComponent.getTopLevelComponent();
        if (topComp == nullptr)
            return;

        void* handle = topComp->getWindowHandle();
        if (handle == nullptr)
            return;

        NSView* rootView = (__bridge NSView*)handle;
        NSWindow* nsWin = [rootView window];
        if (nsWin == nil)
            return;

        auto compRectInTop = topComp->getLocalArea(&targetComponent, targetComponent.getLocalBounds());
        NSRect rootBounds = [rootView bounds];
        NSRect viewRect;
        if ([rootView isFlipped])
        {
            viewRect = NSMakeRect(compRectInTop.getX(),
                                  compRectInTop.getY(),
                                  compRectInTop.getWidth(),
                                  compRectInTop.getHeight());
        }
        else
        {
            viewRect = NSMakeRect(compRectInTop.getX(),
                                  rootBounds.size.height - (compRectInTop.getY() + compRectInTop.getHeight()),
                                  compRectInTop.getWidth(),
                                  compRectInTop.getHeight());
        }

        NSRect winRect = [rootView convertRect:viewRect toView:nil];
        NSRect screenRect = [nsWin convertRectToScreen:winRect];

        overlayWindow = [[PresetHostOverlayWindow alloc]
            initWithContentRect:screenRect
                      styleMask:NSWindowStyleMaskBorderless
                        backing:NSBackingStoreBuffered
                          defer:NO];

        [overlayWindow setOpaque:NO];
        [overlayWindow setBackgroundColor:[NSColor clearColor]];
        [overlayWindow setHasShadow:NO];
        [overlayWindow setLevel:NSFloatingWindowLevel];
        [overlayWindow setAcceptsMouseMovedEvents:YES];
        [overlayWindow setReleasedWhenClosed:NO];

        PresetHostOverlayView* view = [[PresetHostOverlayView alloc]
            initWithFrame:NSMakeRect(0, 0, screenRect.size.width, screenRect.size.height)];
        view.overlayMode = mode;
        view.existingOCRRect = NSMakeRect(currentRegion.getX(),
                                          currentRegion.getY(),
                                          currentRegion.getWidth(),
                                          currentRegion.getHeight());
        view.existingTagOCRRect = NSMakeRect(currentTagRegion.getX(),
                                             currentTagRegion.getY(),
                                             currentTagRegion.getWidth(),
                                             currentTagRegion.getHeight());
        view.existingClickPt = NSMakePoint(currentClickPoint.x, currentClickPoint.y);

        Impl* rawSelf = this;
        view.onRegionDone = ^(juce::Rectangle<int> r) {
            auto cb = onRegionPicked;
            rawSelf->closeOverlay();
            if (cb)
                cb(r);
        };
        view.onPointDone = ^(juce::Point<int> p) {
            auto cb = onPointPicked;
            rawSelf->closeOverlay();
            if (cb)
                cb(p);
        };
        view.onCancel = ^{
            rawSelf->closeOverlay();
        };

        [overlayWindow setContentView:view];
        parentWindow = nsWin;
        [nsWin addChildWindow:overlayWindow ordered:NSWindowAbove];
        [overlayWindow makeKeyAndOrderFront:nil];
        [overlayWindow makeFirstResponder:view];
    }
};

PluginWindowOverlay::PluginWindowOverlay() : impl(std::make_unique<Impl>()) {}
PluginWindowOverlay::~PluginWindowOverlay() { dismiss(); }

void PluginWindowOverlay::beginSelectingOCRRegion(juce::Component& targetComponent,
                                                  juce::Rectangle<int> currentRegion,
                                                  juce::Rectangle<int> currentTagRegion,
                                                  juce::Point<int> currentClickPoint,
                                                  std::function<void(juce::Rectangle<int>)> onRegionPicked)
{
    impl->showOverlay(targetComponent, 0, currentRegion, currentTagRegion, currentClickPoint, std::move(onRegionPicked), nullptr);
}

void PluginWindowOverlay::beginSelectingTagOCRRegion(juce::Component& targetComponent,
                                                       juce::Rectangle<int> currentRegion,
                                                       juce::Rectangle<int> currentTagRegion,
                                                       juce::Point<int> currentClickPoint,
                                                       std::function<void(juce::Rectangle<int>)> onRegionPicked)
{
    impl->showOverlay(targetComponent, 1, currentRegion, currentTagRegion, currentClickPoint, std::move(onRegionPicked), nullptr);
}

void PluginWindowOverlay::beginSelectingClickPoint(juce::Component& targetComponent,
                                                   juce::Rectangle<int> currentRegion,
                                                   juce::Rectangle<int> currentTagRegion,
                                                   juce::Point<int> currentClickPoint,
                                                   std::function<void(juce::Point<int>)> onPointPicked)
{
    impl->showOverlay(targetComponent, 2, currentRegion, currentTagRegion, currentClickPoint, nullptr, std::move(onPointPicked));
}

void PluginWindowOverlay::dismiss()
{
    if (impl)
        impl->closeOverlay();
}

bool PluginWindowOverlay::isActive() const noexcept
{
    return impl && impl->overlayWindow != nil;
}

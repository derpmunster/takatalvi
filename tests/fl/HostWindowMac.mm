#include "HostWindow.h"
#import <AppKit/AppKit.h>
#include <mach/mach.h>
#include <malloc/malloc.h>
#include <cstdio>

// Built without ARC.
namespace window {

static NSView* view (void* v) { return static_cast<NSView*> (v); }

bool available() { return true; }

void start()
{
    [NSApplication sharedApplication];
    [NSApp setActivationPolicy: NSApplicationActivationPolicyAccessory];
    [NSApp finishLaunching];
}

void pump (double seconds)
{
    @autoreleasepool
    {
        NSDate* end = [NSDate dateWithTimeIntervalSinceNow: seconds];
        for (;;)
        {
            NSEvent* e = [NSApp nextEventMatchingMask: NSEventMaskAny untilDate: end inMode: NSDefaultRunLoopMode dequeue: YES];
            if (e != nil) [NSApp sendEvent: e];
            if ([end timeIntervalSinceNow] <= 0) break;
        }
    }
}

void* openFrame (int width, int height)
{
    NSWindow* w = [[NSWindow alloc] initWithContentRect: NSMakeRect (20, 20, width + 20, height + 40) styleMask: NSWindowStyleMaskBorderless backing: NSBackingStoreBuffered defer: NO];
    [w setReleasedWhenClosed: YES];
    // JUCE asks the system which window lies under the mouse, so nothing may cover this one: not at the
    // bottom of the screen, where the Dock is, and above everything else.
    const NSRect screen = [[NSScreen mainScreen] visibleFrame];
    [w setFrameTopLeftPoint: NSMakePoint (NSMinX (screen) + 60, NSMaxY (screen) - 60)];
    [w setLevel: NSStatusWindowLevel];
    NSView* frame = [[NSView alloc] initWithFrame: NSMakeRect (10, 10, width, height)];
    [[w contentView] addSubview: frame];
    [frame release];
    [w orderFrontRegardless];
    return frame;
}

void fitFrame (void* frame, Size s)
{
    NSWindow* w = [view (frame) window];
    const NSPoint topLeft = NSMakePoint (NSMinX ([w frame]), NSMaxY ([w frame])); // a window grows down and to the right
    [w setContentSize: NSMakeSize (s.width + 20, s.height + 40)];
    [w setFrameTopLeftPoint: topLeft];
    [view (frame) setFrame: NSMakeRect (10, 10, s.width, s.height)];
}

void closeFrame (void* frame) { @autoreleasepool { [[view (frame) window] close]; } }
int childrenOf (void* frame) { return static_cast<int> ([[view (frame) subviews] count]); }
bool isInside (void* child, void* frame) { return child != nullptr && [view (child) superview] == view (frame); }

Size sizeOf (void* child)
{
    const NSSize s = [view (child) frame].size;
    return { static_cast<int> (s.width + 0.5), static_cast<int> (s.height + 0.5) };
}

void positionOf (void* child, void* frame, int& x, int& y)
{
    const NSRect r = [view (child) convertRect: [view (child) bounds] toView: view (frame)];
    x = static_cast<int> (r.origin.x);
    y = static_cast<int> ([view (frame) isFlipped] ? r.origin.y : [view (frame) bounds].size.height - r.origin.y - r.size.height);
}

void mouse (void* child, Mouse kind, int x, int y)
{
    @autoreleasepool
    {
        NSView* v = view (child);
        const NSEventType types[] = { NSEventTypeLeftMouseDown, NSEventTypeLeftMouseDragged, NSEventTypeLeftMouseUp, NSEventTypeRightMouseDown, NSEventTypeRightMouseUp };
        const NSPoint at = [v convertPoint: NSMakePoint (x, [v isFlipped] ? y : [v bounds].size.height - y) toView: nil];
        NSEvent* e = [NSEvent mouseEventWithType: types[static_cast<int> (kind)] location: at modifierFlags: 0 timestamp: [[NSProcessInfo processInfo] systemUptime]
                                    windowNumber: [[v window] windowNumber] context: nil eventNumber: 0 clickCount: 1 pressure: 1];
        const NSInteger under = [NSWindow windowNumberAtPoint: [[v window] convertPointToScreen: at] belowWindowWithWindowNumber: 0];
        if (kind != Mouse::Drag && under != [[v window] windowNumber])
            std::printf ("      the mouse at %d, %d: window %ld lies over FL's\n", x, y, static_cast<long> (under));
        switch (kind)
        {
            case Mouse::Down:      [v mouseDown: e]; break;
            case Mouse::Drag:      [v mouseDragged: e]; break;
            case Mouse::Up:        [v mouseUp: e]; break;
            case Mouse::RightDown: [v rightMouseDown: e]; break;
            case Mouse::RightUp:   [v rightMouseUp: e]; break;
        }
    }
    pump (0.02); // in a host, JUCE takes a press and a release at the next turn of the loop, but a drag at once
}

std::vector<std::uint32_t> picture (void* child, int& width)
{
    @autoreleasepool
    {
        NSView* v = view (child);
        NSBitmapImageRep* r = [v bitmapImageRepForCachingDisplayInRect: [v bounds]];
        [v cacheDisplayInRect: [v bounds] toBitmapImageRep: r];
        width = static_cast<int> ([r pixelsWide]);
        std::vector<std::uint32_t> out;
        for (NSInteger y = 0; y < [r pixelsHigh]; ++y)
            for (NSInteger x = 0; x < [r pixelsWide]; ++x)
            {
                NSUInteger p[5] = {};
                [r getPixel: p atX: x y: y];
                out.push_back (static_cast<std::uint32_t> ((p[0] & 255) << 16 | (p[1] & 255) << 8 | (p[2] & 255)));
            }
        return out;
    }
}

void giveKeys (void* frame) { [[view (frame) window] makeFirstResponder: nil]; }
bool hasKeys (void* frame) { return [[view (frame) window] firstResponder] == [view (frame) window]; }

int handles() { return 0; }

std::size_t memory()
{
    malloc_statistics_t s {};
    malloc_zone_statistics (nullptr, &s);
    return s.size_in_use;
}

} // namespace window

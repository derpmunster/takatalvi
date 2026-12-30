#include "HostWindow.h"
#import <AppKit/AppKit.h>
#include <mach/mach.h>
#include <malloc/malloc.h>
#include <unistd.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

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

/** What macOS tells of the computer's own pointer. The test's mouse is another one: its events go straight to the view. */
static bool ofThePointer (NSEvent* e)
{
    constexpr NSEventMask pointer = NSEventMaskMouseMoved | NSEventMaskMouseEntered | NSEventMaskMouseExited | NSEventMaskCursorUpdate | NSEventMaskLeftMouseDragged | NSEventMaskRightMouseDragged;
    return (pointer & NSEventMaskFromType ([e type])) != 0;
}

void pump (double seconds)
{
    @autoreleasepool
    {
        NSDate* end = [NSDate dateWithTimeIntervalSinceNow: seconds];
        for (;;)
        {
            NSEvent* e = [NSApp nextEventMatchingMask: NSEventMaskAny untilDate: end inMode: NSDefaultRunLoopMode dequeue: YES];
            if (e != nil && ! ofThePointer (e)) [NSApp sendEvent: e];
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

void turn (const std::function<void()>& f) { @autoreleasepool { f(); } }

// Made the way the system makes them, because an NSEvent made by hand never has the right button.
static NSEvent* mouseEvent (CGEventType type, CGMouseButton button, NSPoint at)
{
    const CGFloat height = NSMaxY ([[[NSScreen screens] objectAtIndex: 0] frame]);
    NSPoint place = at; // without a window of its own, the event's place on the screen is its place in the window
    NSEvent* e = nil;
    for (int i = 0; i < 2; ++i)
    {
        CGEventRef made = CGEventCreateMouseEvent (nullptr, type, CGPointMake (place.x, height - place.y), button);
        CGEventSetTimestamp (made, static_cast<CGEventTimestamp> ([[NSProcessInfo processInfo] systemUptime] * 1e9));
        CGEventSetIntegerValueField (made, kCGMouseEventClickState, 1);
        CGEventSetFlags (made, static_cast<CGEventFlags> (0));
        e = [NSEvent eventWithCGEvent: made];
        CFRelease (made);
        const NSPoint got = [e locationInWindow];
        if (std::abs (got.x - at.x) < 0.5 && std::abs (got.y - at.y) < 0.5) break;
        place = NSMakePoint (place.x + at.x - got.x, place.y + at.y - got.y);
    }
    return e;
}

/** The plugin's window may be larger than the screen of a build machine, and the mouse only works on the screen:
    brings the window to where this point of it lies well inside, with room for a drag. */
static void bringOnScreen (NSWindow* w, NSPoint at)
{
    const NSRect inside = NSInsetRect ([[NSScreen mainScreen] visibleFrame], 160, 120);
    const NSPoint p = [w convertPointToScreen: at];
    if (NSPointInRect (p, inside)) return;
    const NSPoint origin = [w frame].origin;
    [w setFrameOrigin: NSMakePoint (std::round (origin.x + NSMidX (inside) - p.x), std::round (origin.y + NSMidY (inside) - p.y))];
}

/** Leaves the computer's own pointer in a corner of the screen that the window does not reach, not even when it is
    dragged larger. macOS tells a window that changes under the pointer where that is, and in the middle of a drag
    JUCE takes the place for the next step of the drag. */
static void parkPointer (NSWindow* w)
{
    const NSRect screen = [[[NSScreen screens] objectAtIndex: 0] frame], taken = NSInsetRect ([w frame], -160, -120);
    for (const NSPoint p : { NSMakePoint (NSMaxX (screen) - 3, 3), NSMakePoint (NSMaxX (screen) - 3, NSMaxY (screen) - 3), NSMakePoint (3, 3), NSMakePoint (3, NSMaxY (screen) - 3) })
        if (! NSPointInRect (p, taken))
        {
            CGWarpMouseCursorPosition (CGPointMake (p.x, NSMaxY (screen) - p.y));
            return;
        }
    std::printf ("      no corner is free for the pointer\n");
}

void mouse (void* child, Mouse kind, int x, int y)
{
    if (kind == Mouse::Down || kind == Mouse::RightDown)
    {
        @autoreleasepool
        {
            NSView* v = view (child);
            bringOnScreen ([v window], [v convertPoint: NSMakePoint (x, [v isFlipped] ? y : [v bounds].size.height - y) toView: nil]);
            parkPointer ([v window]);
        }
        pump (0.1);
    }
    @autoreleasepool
    {
        NSView* v = view (child);
        const bool right = kind == Mouse::RightDown || kind == Mouse::RightUp;
        const CGEventType types[] = { kCGEventLeftMouseDown, kCGEventLeftMouseDragged, kCGEventLeftMouseUp, kCGEventRightMouseDown, kCGEventRightMouseUp };
        const NSPoint at = [v convertPoint: NSMakePoint (x, [v isFlipped] ? y : [v bounds].size.height - y) toView: nil];
        NSEvent* e = mouseEvent (types[static_cast<int> (kind)], right ? kCGMouseButtonRight : kCGMouseButtonLeft, at);
        const NSInteger under = [NSWindow windowNumberAtPoint: [[v window] convertPointToScreen: at] belowWindowWithWindowNumber: 0];
        if (kind != Mouse::Drag && under != [[v window] windowNumber])
            std::printf ("      the mouse at %d, %d: window %ld lies over FL's\n", x, y, static_cast<long> (under));
        if ([e buttonNumber] != (right ? 1 : 0) || std::abs ([e locationInWindow].x - at.x) > 0.5 || std::abs ([e locationInWindow].y - at.y) > 0.5)
            std::printf ("      the mouse at %d, %d became button %ld at %f, %f\n", x, y, static_cast<long> ([e buttonNumber]), [e locationInWindow].x - at.x, [e locationInWindow].y - at.y);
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

void explainMemory()
{
    std::fflush (stdout);
    const auto id = std::to_string (getpid());
    std::system (("heap -s " + id + " | head -70; leaks " + id + " | head -120").c_str());
}

} // namespace window

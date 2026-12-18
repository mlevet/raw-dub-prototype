#include "PhysicalKeys.h"
#import <Cocoa/Cocoa.h>
#import <Carbon/Carbon.h>

namespace RawDub::PhysicalKeys
{
namespace
{
// kVK_ANSI_* are positions on an ANSI keyboard, independent of the layout in use
constexpr int slotKeyCodes[numSlots] = { 12, 13, 14, 15, 17, 16, 32, 34, 31, 35,   // Q W E R T Y U I O P
                                         0, 1, 2, 3, 5, 4 };                         // A S D F G H
constexpr int spaceKeyCode = 49;
}

int slotForMacKeyCode (int keyCode)
{
    for (int i = 0; i < numSlots; ++i)
        if (slotKeyCodes[i] == keyCode)
            return i;
    return -1;
}

std::string labelForSlot (int slot)
{
    if (slot < 0 || slot >= numSlots)
        return {};
    TISInputSourceRef source = TISCopyCurrentKeyboardLayoutInputSource();
    CFDataRef layout = source ? (CFDataRef) TISGetInputSourceProperty (source, kTISPropertyUnicodeKeyLayoutData) : nullptr;
    std::string result;
    if (layout != nullptr)
    {
        UInt32 deadKeys = 0;
        UniCharCount length = 0;
        UniChar chars[4] = {};
        const OSStatus status = UCKeyTranslate ((const UCKeyboardLayout*) CFDataGetBytePtr (layout), (UInt16) slotKeyCodes[slot],
                                                kUCKeyActionDisplay, 0, LMGetKbdType(), kUCKeyTranslateNoDeadKeysBit,
                                                &deadKeys, 4, &length, chars);
        if (status == noErr && length > 0)
        {
            NSString* str = [[NSString stringWithCharacters: chars length: length] uppercaseString];
            result = std::string ([str UTF8String]);
        }
    }
    if (source != nullptr)
        CFRelease (source);
    return result;
}

Monitor::Monitor (std::function<bool (const Event&)> callback) : fn (std::move (callback))
{
    auto* self = this;
    id handle = [NSEvent addLocalMonitorForEventsMatchingMask: (NSEventMaskKeyDown | NSEventMaskKeyUp)
                                                      handler: ^NSEvent* (NSEvent* event)
    {
        Event e;
        e.down = event.type == NSEventTypeKeyDown;
        e.repeat = e.down && event.isARepeat;
        const auto flags = event.modifierFlags;
        e.shift = (flags & NSEventModifierFlagShift) != 0;
        e.alt = (flags & NSEventModifierFlagOption) != 0;
        e.commandOrControl = (flags & (NSEventModifierFlagCommand | NSEventModifierFlagControl)) != 0;
        e.space = event.keyCode == spaceKeyCode;
        e.slot = slotForMacKeyCode ((int) event.keyCode);
        if (e.slot < 0 && ! e.space)
            return event;
        return self->fn (e) ? nil : event;
    }];
    token = (void*) CFBridgingRetain (handle);
}

Monitor::~Monitor()
{
    if (token != nullptr)
    {
        id handle = CFBridgingRelease (token);
        [NSEvent removeMonitor: handle];
    }
}
}

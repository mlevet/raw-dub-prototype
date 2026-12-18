#pragma once
#include <functional>
#include <string>

namespace RawDub
{
// Keys by physical position (Phase C, C3). JUCE reports the character a key makes, which moves around with the
// keyboard layout (AZERTY / QWERTY); a drum pad needs the position. On macOS the key codes are positional, so a
// local event monitor reads them directly; the label shown on a pad is the character that position makes in the
// layout in use. Slots 0-9 are the top letter row (Q..P positions), 10-15 the first six of the home row (A..H).
// Other platforms: no monitor (the callbacks never fire) and QWERTY labels; keyboard performance is macOS-only for now.
namespace PhysicalKeys
{
    struct Event
    {
        int slot = -1;          // 0..15, or -1 for a key that is no pad
        bool down = false;
        bool repeat = false;
        bool shift = false, alt = false, commandOrControl = false;
        bool space = false;
    };

    constexpr int numSlots = 16;
    // the character the pad's physical key makes in the current layout, upper case ("" if unknown)
    std::string labelForSlot (int slot);
    // pure mapping, for tests: macOS virtual key code -> slot (or -1)
    int slotForMacKeyCode (int keyCode);

    // Installs the monitor for the life of the object. The callback runs on the message thread and returns true
    // when it used the key (the key is then not delivered to anything else).
    class Monitor
    {
    public:
        explicit Monitor (std::function<bool (const Event&)> callback);
        ~Monitor();
        Monitor (const Monitor&) = delete;
        Monitor& operator= (const Monitor&) = delete;
    private:
        void* token = nullptr;
        std::function<bool (const Event&)> fn;
    };
}
}

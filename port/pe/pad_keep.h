#pragma once
#include <stdint.h>

namespace vp {
namespace pe {

// A wheel made to be held: point while holding, let go to pick. With L3 + R3 as the buttons,
// letting go tilts a stick, which picks something. So when a mod's menu opens while both are
// down, the mod goes on seeing them down until the player picks (stick and Cross), goes back
// (Circle) or presses another button, which lets go with the sticks centred.
class PadKeep {
public:
    static constexpr uint16_t kSticks = 0x00C0, kAccept = 0x1000, kBack = 0x2000;
    static constexpr int kPointed = 19000;
    static constexpr uint32_t kCentreMs = 200, kLetGoMs = 120, kTapMs = 120;

    void step(uint16_t* buttons, int16_t axes[4], bool menu, uint32_t ms);
    bool keeping() const { return state_ == State::Kept; }

private:
    enum class State : uint8_t { Free, Held, Kept, Spent, Centre, LetGo, Tap };
    void go(State s, uint32_t ms) { state_ = s, since_ = ms; }

    State state_ = State::Free;
    uint16_t last_ = 0, swallowed_ = 0, tap_ = 0;
    uint32_t since_ = 0;
};

}
}

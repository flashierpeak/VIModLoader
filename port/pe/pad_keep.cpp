#include "pad_keep.h"

namespace vp {
namespace pe {
namespace {

bool pointed(const int16_t axes[4]) {
    for (int i = 0; i < 4; i += 2) {
        const int64_t x = axes[i], y = axes[i + 1];
        if (x * x + y * y >= int64_t{PadKeep::kPointed} * PadKeep::kPointed) return true;
    }
    return false;
}

}

void PadKeep::step(uint16_t* buttons, int16_t axes[4], bool menu, uint32_t ms) {
    const uint16_t now = *buttons, fresh = now & static_cast<uint16_t>(~last_ & ~kSticks);
    const bool both = (now & kSticks) == kSticks;
    last_ = now, swallowed_ &= now;
    if (!menu && state_ >= State::Kept) go(both ? State::Spent : State::Free, ms);
    switch (state_) {
    case State::Free:
        if (both) go(menu ? State::Spent : State::Held, ms);
        break;
    case State::Held:
        if (!both) go(menu ? State::Kept : State::Free, ms);
        break;
    case State::Kept:
        if (both) go(State::Spent, ms);
        else if (fresh & kBack) tap_ = kBack, swallowed_ |= kBack, go(State::Centre, ms);
        else if (fresh & kAccept) swallowed_ |= pointed(axes) ? kAccept : 0, go(State::Free, ms);
        else if (fresh && !pointed(axes)) tap_ = 0, go(State::Centre, ms);
        break;
    case State::Spent:
        if (!both) go(State::Free, ms);
        break;
    case State::Centre:
        if (ms - since_ >= kCentreMs) go(State::LetGo, ms);
        break;
    case State::LetGo:
        if (ms - since_ >= kLetGoMs) go(tap_ ? State::Tap : State::Free, ms);
        break;
    case State::Tap:
        if (ms - since_ >= kTapMs) go(State::Free, ms);
        break;
    }
    uint16_t shown = now & static_cast<uint16_t>(~swallowed_);
    if (state_ == State::Centre || state_ == State::LetGo || state_ == State::Tap) {
        shown = state_ == State::Centre ? kSticks : state_ == State::Tap ? tap_ : 0;
        for (int i = 0; i < 4; i++) axes[i] = 0;
    } else if (state_ == State::Kept) shown |= kSticks;
    *buttons = shown;
}

}
}

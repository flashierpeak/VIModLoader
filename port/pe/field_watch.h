#pragma once
#include <stdint.h>

namespace vp {
namespace pe {

int caret_at_end(const wchar_t* s, int n);
int caret_at_end(const char* s);

struct FieldPress { uint32_t id, age; };
class FieldWatch {
public:
    static constexpr uint32_t kPressMs = 2500, kGoneMs = 700;

    void drew(int erase) { texts_ = true, caret_ = caret_ > erase + 1 ? caret_ : erase + 1; }
    void take(FieldWatch* drawn) { texts_ = drawn->texts_, caret_ = drawn->caret_, drawn->texts_ = false, drawn->caret_ = 0; }
    bool painted(uint32_t ms, FieldPress press);
    bool showing() const { return showing_; }
    bool live(uint32_t ms, FieldPress press);
    int erase() const { return erase_; }

private:
    bool answer(FieldPress press);

    bool texts_ = false, showing_ = false, seen_ = false;
    int caret_ = 0, erase_ = 0;
    uint32_t seen_at_ = 0, gone_at_ = 0, answered_ = 0;
};

}
}

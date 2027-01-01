#pragma once
#include <stdint.h>

namespace vp {
namespace pe {

void field_text(const wchar_t* s, int n);
void field_live_text(const char* s);
void field_painted(void* painted, void* keys);
void field_caret(void* window);
void field_gone(void* window);

}
}

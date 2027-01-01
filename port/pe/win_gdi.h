// Partly from GoodLoader, by xS3Cx (GPL-3.0), itself made from VIModLoader 0.34. Modified in 2027. See THIRD-PARTY.md.
#pragma once
#include <stdint.h>

#include "abi.h"

namespace vp {
namespace pe {

struct Bits { uint32_t* px; int w, h, stride; };

enum : uint32_t { kGdiDc = 0x56504443, kGdiBitmap = 0x5650424d, kGdiFont = 0x56504654 };
struct GdiFont { uint32_t mark; float size; uint16_t weight; bool italic, mono, narrow, hard; };
struct DcText { GdiFont* font; uint32_t color, back, align; bool opaque; };
DcText* dc_text(void* dc);
GdiFont* gdi_font(void* object);
GdiFont* gdi_stock_font();
struct Table;
const Table* gdi_text_table();
bool dc_bits(void* dc, Bits* out);
void input_note();
struct FieldPress input_last_press();
int window_type(void* window, uint32_t code, bool key);
bool window_shift();
int window_mouse_button(int vk);
void input_hide_from_game();
bool input_waiting();
void input_answered();
bool window_fills(int w, int h);
const void* window_front();
bool window_has_focus();
bool window_in_charge();

const Table* window_table();
const Table* input_table();
const Table* gdi_table();
const Table* gdiplus_table();
const Table* gdiplus_text_table();

}
}

// Based on VISE (MIT). See THIRD-PARTY.md.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace vp {
namespace pe {

/* The pages that mods add to VISE's own menu, vise-menu.asi. Here whatever wants to show them reads them. */

constexpr int kMenuPages = 64, kMenuRows = 512, kMenuOptions = 64;
constexpr size_t kMenuId = 65, kMenuLabel = 81, kMenuAbout = 241;

enum class MenuKind : uint8_t { Action, Toggle, Int, Float, List, Header, Info };

struct MenuPage {
    uint64_t handle;
    const void* owner;
    char id[kMenuId], title[kMenuLabel], about[kMenuAbout];
};
struct MenuRow {
    uint64_t handle;
    const void* owner;
    void *fn, *user;
    double value, least, most, step;
    char* options;
    uint32_t due;
    MenuKind kind;
    bool hidden;
    char page[kMenuId], label[kMenuLabel], about[kMenuAbout];
};

uint32_t menu_version();
int menu_page_count();
const MenuPage& menu_page(int i);
int menu_row_count();
const MenuRow& menu_row(int i);
const char* menu_option(const MenuRow& row, int i);
int menu_decimals(const MenuRow& row);
const char* menu_module(const void* owner);

/* What the player does with a row. Its mod hears about it in its next turn. */
bool menu_put(uint64_t row, double value);
void menu_shown(bool open);

struct Table;
const Table* vise_menu_table();
void vise_menu_frame();

}
}

// Based on ViceHook (MIT). See THIRD-PARTY.md.
#pragma once
#include <stdint.h>

namespace vp {

constexpr int kPhoneApps = 14;
constexpr uint32_t kPhoneVisible = 24;
constexpr int kPhoneHomeMax = 64;
constexpr uint32_t kPhoneQuiet = 20;
constexpr uint32_t kPhoneExit = 10;

struct PhoneGame {
    uint64_t new_object;
    uint64_t young, old, cards;
    uint64_t array_type;
    uint64_t new_array;
    uint64_t label_text;
};
void phone_install(const PhoneGame& game, void (*log)(const char*));

bool phone_app_add(uint32_t id, uint64_t icon, uint32_t label = 0);
bool phone_app_remove(uint32_t id);
int phone_app_shown(uint32_t id);
bool phone_icon_used(uint64_t icon);
bool phone_app_badge(uint32_t id, bool on);

int phone_home(uint32_t* ids, uint32_t* flags, int cap);
int phone_home_generation();
uint32_t phone_focused();
uint32_t phone_last_focus();
bool phone_open();
uint32_t phone_home_focus();
bool phone_tile_name(uint32_t id, char* out, int cap);

bool phone_select_hold(uint32_t param);
bool phone_select_let_go(uint32_t param);
uint32_t phone_select_taken();
bool phone_select_count(uint32_t param, uint32_t* presses);
constexpr uint32_t kPhoneReminders = 32;
enum { kPhoneReminderText = 1, kPhoneReminderSocial, kPhoneReminderNews };
struct PhoneReminder { uint32_t source, title, action; int32_t kind; };
int phone_reminders(PhoneReminder* out, int cap);

void phone_frame();

struct PhoneStats {
    uint64_t notices;
    uint64_t lists;
    uint64_t added;
    uint64_t messages;
    const char* problem;
};
PhoneStats phone_stats();
void phone_reset();

}

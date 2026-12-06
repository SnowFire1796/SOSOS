#include "sosos/window_manager.hpp"
#include <stdint.h>

namespace {
using namespace sosos::wm;

bool create_window(Manager& manager, uint32_t owner, uint32_t surface,
                   Rect bounds, Handle* handle, const char* title = "Test Window") {
    return manager.create(owner, surface, bounds, 120U, 80U,
                          Movable | Resizable | Closable, title, handle);
}
}

int main() {
    using namespace sosos::wm;
    Manager manager;
    if (!manager.initialize(800U, 600U)) return 1;
    if (manager.initialize(100U, 100U)) return 2;

    Handle first{}, second{};
    if (!create_window(manager, 10U, 1U, {20, 30, 300U, 200U}, &first)) return 4;
    if (!create_window(manager, 11U, 2U, {100, 80, 300U, 200U}, &second)) return 5;
    if (manager.get(first) == nullptr || manager.get(second) == nullptr) return 6;
    if (manager.focused().generation != second.generation) return 7;

    Handle hit{};
    if (manager.hit_test(150, 100, &hit) != HitRegion::TitleBar ||
        hit.generation != second.generation) return 8;
    if (manager.move(99U, second, 0, 0)) return 9;
    if (!manager.move(11U, second, -100, -100)) return 10;
    const Window* second_window = manager.get(second);
    if (second_window == nullptr || second_window->bounds.x != 0 ||
        second_window->bounds.y != 0) return 11;

    if (!manager.move(11U, second, 120, 100)) return 12;
    second_window = manager.get(second);
    if (second_window == nullptr || second_window->bounds.x != 120 ||
        second_window->bounds.y != 100) return 13;
    if (!manager.resize(11U, second, 400U, 250U)) return 14;
    second_window = manager.get(second);
    if (second_window == nullptr || second_window->bounds.width != 400U ||
        second_window->bounds.height != 250U) return 15;
    if (manager.resize(11U, second, 40U, 40U)) return 16;
    if (manager.resize(11U, second, 900U, 250U)) return 17;

    if (!manager.pointer_down(180, 112)) return 25;
    if (!manager.pointer_move(220, 142)) return 19;
    if (!manager.pointer_up()) return 20;
    second_window = manager.get(second);
    if (second_window == nullptr || second_window->bounds.x != 160 ||
        second_window->bounds.y != 130) return 21;

    if (!manager.pointer_down(558, 378)) return 22;
    if (!manager.pointer_move(608, 418)) return 23;
    if (!manager.pointer_up()) return 24;
    second_window = manager.get(second);
    if (second_window == nullptr || second_window->bounds.width != 450U ||
        second_window->bounds.height != 290U) return 25;

    if (!manager.pointer_down(550, 144)) return 18;
    second_window = manager.get(second);
    if (second_window == nullptr || (second_window->flags & Minimized) == 0U) return 19;
    if (!manager.restore(11U, second)) return 20;
    if (!manager.pointer_down(570, 144)) return 21;
    second_window = manager.get(second);
    if (second_window == nullptr || (second_window->flags & Maximized) == 0U) return 22;
    if (!manager.pointer_down(762, 14)) return 23;
    second_window = manager.get(second);
    if (second_window == nullptr || (second_window->flags & Maximized) != 0U) return 24;

    if (!manager.maximize(11U, second)) return 26;
    second_window = manager.get(second);
    if (second_window == nullptr || (second_window->flags & Maximized) == 0U ||
        second_window->bounds.width != 800U || second_window->bounds.height != 600U)
        return 27;
    if (!manager.restore(11U, second)) return 28;
    second_window = manager.get(second);
    if (second_window == nullptr || (second_window->flags & Maximized) != 0U ||
        second_window->bounds.width != 450U || second_window->bounds.height != 290U)
        return 29;

    if (!manager.minimize(11U, second)) return 30;
    second_window = manager.get(second);
    if (second_window == nullptr || (second_window->flags & Minimized) == 0U) return 31;
    if (manager.hit_test(200, 150, &hit) != HitRegion::Client ||
        hit.generation != first.generation) return 32;
    if (!manager.restore(11U, second)) return 33;
    if (!manager.set_visible(11U, second, false)) return 34;
    if (manager.hit_test(200, 150, &hit) != HitRegion::Client ||
        hit.generation != first.generation) return 35;
    if (!manager.set_visible(11U, second, true)) return 36;

    const Window* first_window = manager.get(first);
    if (first_window == nullptr) return 37;
    if (!manager.focus(first)) return 38;
    if (manager.focused().generation != first.generation) return 39;
    if (!manager.pointer_down(first_window->bounds.x + 280,
                              first_window->bounds.y + 14)) return 40;
    if (!manager.take_close_request(first)) return 41;
    if (manager.take_close_request(first)) return 42;
    if (manager.destroy(99U, first)) return 43;
    if (!manager.destroy(10U, first)) return 44;
    if (manager.get(first) != nullptr) return 45;

    Handle reused{};
    if (!create_window(manager, 12U, 3U, {10, 10, 200U, 120U}, &reused)) return 46;
    if (reused.slot != first.slot || reused.generation == first.generation ||
        manager.get(first) != nullptr) return 47;

    Manager display_change;
    if (!display_change.initialize(800U, 600U)) return 52;
    Handle display_window{};
    if (!create_window(display_change, 501U, 1U, {600, 400, 180U, 120U},
                       &display_window)) return 53;
    if (!display_change.set_title(501U, display_window, "Editor - SOSOS")) return 54;
    if (display_change.get(display_window) == nullptr ||
        display_change.get(display_window)->title[0] != 'E') return 55;
    if (display_change.set_title(999U, display_window, "Spoofed")) return 56;
    if (display_change.set_title(501U, display_window, "Invalid\nTitle")) return 57;
    if (!display_change.set_title(501U, display_window, "ویرایشگر")) return 68;
    if (static_cast<uint8_t>(display_change.get(display_window)->title[0]) != 0xD9U)
        return 69;
    if (display_change.set_title(501U, display_window, "\\xC0\\xAF")) return 70;
    if (!display_change.maximize(501U, display_window)) return 58;
    if (!display_change.resize_display(1024U, 768U)) return 59;
    const Window* resized_window = display_change.get(display_window);
    if (resized_window == nullptr || resized_window->bounds.width != 1024U ||
        resized_window->bounds.height != 768U) return 60;
    if (display_change.resize_display(100U, 100U)) return 61;
    if (!display_change.restore(501U, display_window)) return 62;
    resized_window = display_change.get(display_window);
    if (resized_window == nullptr || resized_window->bounds.x != 600 ||
        resized_window->bounds.y != 400) return 63;

    Manager owner_cleanup;
    if (!owner_cleanup.initialize(800U, 600U)) return 64;
    Handle owner_a{}, owner_b{}, owner_c{};
    if (!create_window(owner_cleanup, 700U, 1U, {10, 10, 200U, 120U}, &owner_a) ||
        !create_window(owner_cleanup, 700U, 2U, {30, 30, 200U, 120U}, &owner_b) ||
        !create_window(owner_cleanup, 701U, 3U, {50, 50, 200U, 120U}, &owner_c)) return 65;
    if (!owner_cleanup.revoke_owner(700U) || owner_cleanup.get(owner_a) != nullptr ||
        owner_cleanup.get(owner_b) != nullptr || owner_cleanup.get(owner_c) == nullptr) return 66;
    if (owner_cleanup.revoke_owner(700U) || owner_cleanup.revoke_owner(0U)) return 67;

    Handle capacity[kMaxWindows]{};
    Manager full;
    if (!full.initialize(1280U, 720U)) return 48;
    for (uint32_t i = 0U; i < kMaxWindows; ++i) {
        if (!create_window(full, 100U + i, 100U + i,
                           {0, 0, 200U, 120U}, &capacity[i])) return 49;
    }
    Handle overflow{};
    if (create_window(full, 999U, 999U, {0, 0, 200U, 120U}, &overflow)) return 50;
    for (uint32_t i = 0U; i < kMaxWindows; ++i) {
        if (!full.destroy(100U + i, capacity[i])) return 51;
    }
    return 0;
}

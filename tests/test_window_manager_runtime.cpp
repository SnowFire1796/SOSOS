#include "sosos/window_manager_runtime.hpp"
#include <stdint.h>

namespace {
struct State {
    uint32_t applied;
    uint32_t removed;
    uint32_t delivered;
    uint32_t close_requests;
    uint32_t last_owner;
    sosos::wm::Handle last_window;
    sosos::wm::Rect last_bounds;
    bool last_focused;
    bool fail_apply;
    uint32_t fail_remove_surface;
};

bool apply_window(void* context, const sosos::wm::Window& window,
                  bool focused) noexcept {
    auto& state = *static_cast<State*>(context);
    if (state.fail_apply) return false;
    ++state.applied;
    state.last_owner = window.owner_pid;
    state.last_window = {0U, 0U, window.generation};
    state.last_bounds = window.bounds;
    state.last_focused = focused;
    return true;
}
bool remove_window(void* context, uint32_t owner, uint32_t surface) noexcept {
    auto& state = *static_cast<State*>(context);
    ++state.removed;
    state.last_owner = owner;
    return state.fail_remove_surface != surface;
}
bool deliver_input(void* context, uint32_t owner,
                   const sosos::wm::WindowInputEvent& event) noexcept {
    auto& state = *static_cast<State*>(context);
    ++state.delivered;
    state.last_owner = owner;
    state.last_window = event.window;
    return true;
}
bool request_close(void* context, uint32_t owner,
                   sosos::wm::Handle handle) noexcept {
    auto& state = *static_cast<State*>(context);
    ++state.close_requests;
    state.last_owner = owner;
    state.last_window = handle;
    return true;
}
sosos::input::InputEvent mouse(uint8_t buttons, int16_t dx, int16_t dy) {
    return {sosos::input::kEventVersion, sosos::input::EventType::Mouse,
            0U, buttons, 0U, dx, dy};
}
sosos::input::InputEvent key(uint8_t ascii) {
    return {sosos::input::kEventVersion, sosos::input::EventType::Key,
            ascii, 0U, 0U, 0, 0};
}
}

int main() {
    using namespace sosos::wm;
    State state{};
    Runtime runtime;
    Backend backend{&state, apply_window, remove_window, deliver_input, request_close};
    if (!runtime.initialize(800U, 600U, backend)) return 1;

    Handle first{}, second{};
    if (!runtime.create_window(10U, 101U, {10, 10, 300U, 200U},
                               120U, 80U, kCreationFlags, "Terminal", &first)) return 2;
    if (!runtime.create_window(20U, 202U, {100, 80, 300U, 200U},
                               120U, 80U, kCreationFlags, "Editor", &second)) return 3;
    Handle third{};
    if (!runtime.create_window(30U, 303U, {500, 300, 200U, 120U},
                               100U, 80U, kCreationFlags, "Monitor", &third)) return 4;
    if (runtime.manager().focused().generation != third.generation) return 5;

    if (!runtime.handle_input(mouse(1U, 150, 90))) return 5;
    if (runtime.manager().focused().generation != second.generation) return 51;
    // Minimize and maximize titlebar controls must execute, not merely focus.
    State chrome_state{};
    Runtime chrome;
    Backend chrome_backend{&chrome_state, apply_window, remove_window,
                           deliver_input, request_close};
    if (!chrome.initialize(800U, 600U, chrome_backend)) return 52;
    Handle chrome_first{}, chrome_second{};
    if (!chrome.create_window(40U, 401U, {100, 100, 300U, 200U},
            120U, 80U, kCreationFlags, "Chrome A", &chrome_first)) return 53;
    if (!chrome.create_window(41U, 402U, {450, 100, 300U, 200U},
            120U, 80U, kCreationFlags, "Chrome B", &chrome_second)) return 54;
    if (!chrome.handle_input(mouse(1U, 688, 110))) return 55;
    (void)chrome.handle_input(mouse(0U, 0, 0));
    const Window* minimized = chrome.manager().get(chrome_second);
    if (minimized == nullptr || (minimized->flags & Minimized) == 0U ||
        chrome.manager().focused().generation != chrome_first.generation) return 56;
    if (!chrome.handle_input(mouse(1U, -326, 0))) return 57;
    (void)chrome.handle_input(mouse(0U, 0, 0));
    const Window* maximized = chrome.manager().get(chrome_first);
    if (maximized == nullptr || (maximized->flags & Maximized) == 0U ||
        maximized->bounds.width != 800U || maximized->bounds.height != 600U) return 58;
    if (!chrome.handle_input(mouse(1U, 400, -100))) return 59;
    (void)chrome.handle_input(mouse(0U, 0, 0));
    const Window* restored = chrome.manager().get(chrome_first);
    if (restored == nullptr || (restored->flags & Maximized) != 0U ||
        restored->bounds.x != 100 || restored->bounds.y != 100 ||
        restored->bounds.width != 300U || restored->bounds.height != 200U) return 60;
    if (!runtime.handle_input(mouse(1U, 30, 20))) return 6;
    if (!runtime.handle_input(mouse(0U, 0, 0))) return 7;
    const Window* moved = runtime.manager().get(second);
    if (moved == nullptr || moved->bounds.x != 130 || moved->bounds.y != 100) return 8;

    if (!runtime.handle_input(mouse(1U, 249, 189))) return 9;
    if (!runtime.handle_input(mouse(1U, 20, 15))) return 10;
    if (!runtime.handle_input(mouse(0U, 0, 0))) return 11;
    moved = runtime.manager().get(second);
    if (moved == nullptr || moved->bounds.width != 320U ||
        moved->bounds.height != 215U) return 12;

    if (!runtime.handle_input(mouse(1U, -389, -244))) return 13;
    if (state.last_owner != 10U || state.delivered == 0U) return 14;
    if (!runtime.process_exit(30U)) return 15;
    if (runtime.manager().get(third) != nullptr || state.removed != 1U) return 16;
    if (!runtime.handle_input(mouse(1U, 730, 520))) return 17;
    if (state.last_owner != 10U || state.delivered < 2U) return 18;
    if (!runtime.handle_input(mouse(0U, 0, 0))) return 19;
    if (!runtime.handle_input(key('x'))) return 20;
    if (state.last_owner != 10U || state.delivered < 3U) return 21;

    if (!runtime.set_title(10U, first, "ویرایشگر")) return 20;
    if (runtime.set_title(99U, first, "Spoof")) return 21;
    if (!runtime.resize_display(1024U, 768U)) return 22;

    if (!runtime.process_exit(10U)) return 23;
    if (runtime.manager().get(first) != nullptr || runtime.manager().get(second) == nullptr ||
        state.removed != 2U) return 24;

    if (!runtime.handle_input(mouse(1U, -360, -476))) return 25;
    if (state.close_requests != 1U || state.last_owner != 20U) return 26;

    if (!runtime.destroy_window(20U, second)) return 27;
    if (runtime.manager().get(second) != nullptr || state.removed != 3U) return 28;
    if (!runtime.process_exit(20U)) return 29;
    if (!runtime.process_exit(20U)) return 51;

    State failing{};
    failing.fail_apply = true;
    Runtime rejected;
    Backend bad_backend{&failing, apply_window, remove_window, deliver_input, request_close};
    if (!rejected.initialize(800U, 600U, bad_backend)) return 30;
    Handle rejected_handle{};
    if (rejected.create_window(30U, 303U, {10, 10, 200U, 120U},
                               100U, 80U, kCreationFlags, "Rollback", &rejected_handle))
        return 31;
    if (rejected.manager().get(rejected_handle) != nullptr || failing.removed != 1U)
        return 32;

    // A failed compositor detach during creation rollback must remain
    // owned by Runtime until a later retry succeeds.
    State rollback_cleanup{};
    rollback_cleanup.fail_apply = true;
    rollback_cleanup.fail_remove_surface = 808U;
    Runtime rollback_retry;
    Backend rollback_backend{&rollback_cleanup, apply_window, remove_window,
                             deliver_input, request_close};
    if (!rollback_retry.initialize(800U, 600U, rollback_backend)) return 47;
    Handle rollback_handle{};
    if (rollback_retry.create_window(88U, 808U, {20, 20, 220U, 140U},
            100U, 80U, kCreationFlags, "Rollback retry", &rollback_handle)) return 48;
    if (rollback_retry.manager().get(rollback_handle) != nullptr ||
        rollback_retry.pending_removal_count() != 1U ||
        rollback_cleanup.removed != 1U) return 49;
    rollback_cleanup.fail_apply = false;
    rollback_cleanup.fail_remove_surface = 0U;
    if (rollback_retry.retry_pending_removals() != 0U ||
        rollback_retry.pending_removal_count() != 0U ||
        rollback_cleanup.removed != 2U) return 50;

    // A repaint failure on a surviving window cannot make an already
    // committed destroy ambiguous to the IPC dispatcher.
    State repaint{};
    Runtime committed;
    Backend repaint_backend{&repaint, apply_window, remove_window,
                            deliver_input, request_close};
    if (!committed.initialize(800U, 600U, repaint_backend)) return 40;
    Handle committed_first{}, committed_second{};
    if (!committed.create_window(80U, 801U, {10, 10, 220U, 140U},
                                 100U, 80U, kCreationFlags, "Committed A",
                                 &committed_first)) return 41;
    if (!committed.create_window(81U, 802U, {250, 10, 220U, 140U},
                                 100U, 80U, kCreationFlags, "Committed B",
                                 &committed_second)) return 42;
    repaint.fail_apply = true;
    if (!committed.destroy_window(80U, committed_first)) return 43;
    if (committed.manager().get(committed_first) != nullptr ||
        repaint.removed != 1U) return 44;
    repaint.fail_apply = false;
    if (!committed.process_exit(81U)) return 45;
    if (committed.manager().get(committed_second) != nullptr ||
        repaint.removed != 2U) return 46;

    // A failed compositor detach must not erase the WM's only ownership
    // record. The supervisor can retry; already-detached surfaces are safe
    // because Backend::remove_window is explicitly idempotent.
    State partial{};
    Runtime retryable;
    Backend retry_backend{&partial, apply_window, remove_window, deliver_input, request_close};
    if (!retryable.initialize(800U, 600U, retry_backend)) return 33;
    Handle retry_first{}, retry_second{};
    if (!retryable.create_window(77U, 701U, {20, 20, 220U, 140U},
                                 100U, 80U, kCreationFlags, "Retry A", &retry_first)) return 34;
    if (!retryable.create_window(77U, 702U, {260, 20, 220U, 140U},
                                 100U, 80U, kCreationFlags, "Retry B", &retry_second)) return 35;
    partial.fail_remove_surface = 702U;
    if (retryable.process_exit(77U)) return 36;
    if (retryable.manager().get(retry_first) == nullptr ||
        retryable.manager().get(retry_second) == nullptr) return 37;
    partial.fail_remove_surface = 0U;
    if (!retryable.process_exit(77U)) return 38;
    if (retryable.manager().get(retry_first) != nullptr ||
        retryable.manager().get(retry_second) != nullptr) return 39;
    if (!retryable.process_exit(77U)) return 52;

    // Model mutations remain committed when a compositor update fails.
    // The failed presentation is retried rather than reported as an
    // operation failure that could cause clients to replay the mutation.
    State deferred_sync{};
    Runtime sync_runtime;
    Backend sync_backend{&deferred_sync, apply_window, remove_window,
                         deliver_input, request_close};
    if (!sync_runtime.initialize(800U, 600U, sync_backend)) return 53;
    Handle sync_window{};
    if (!sync_runtime.create_window(90U, 901U, {10, 10, 220U, 140U},
            100U, 80U, kCreationFlags, "Deferred sync", &sync_window)) return 54;
    deferred_sync.fail_apply = true;
    if (!sync_runtime.move_window(90U, sync_window, 35, 45)) return 55;
    const Window* moved_window_state = sync_runtime.manager().get(sync_window);
    if (moved_window_state == nullptr || moved_window_state->bounds.x != 35 || moved_window_state->bounds.y != 45 ||
        !sync_runtime.sync_pending()) return 56;
    deferred_sync.fail_apply = false;
    if (sync_runtime.retry_pending_removals() != 0U ||
        sync_runtime.sync_pending()) return 57;
    if (!sync_runtime.has_windows(90U) ||
        !sync_runtime.process_exit(90U) ||
        sync_runtime.has_windows(90U) ||
        !sync_runtime.process_exit(90U)) return 58;

    // A repaint failure on an unrelated surviving window must not strand
    // an exited client's process/authority record after its windows are gone.
    State exit_repaint{};
    Runtime exit_runtime;
    Backend exit_backend{&exit_repaint, apply_window, remove_window,
                         deliver_input, request_close};
    if (!exit_runtime.initialize(800U, 600U, exit_backend)) return 59;
    Handle exiting_window{}, surviving_window{};
    if (!exit_runtime.create_window(91U, 911U, {10, 10, 220U, 140U},
            100U, 80U, kCreationFlags, "Exiting", &exiting_window)) return 60;
    if (!exit_runtime.create_window(92U, 912U, {250, 10, 220U, 140U},
            100U, 80U, kCreationFlags, "Survivor", &surviving_window)) return 61;
    exit_repaint.fail_apply = true;
    if (!exit_runtime.process_exit(91U)) return 62;
    if (exit_runtime.manager().get(exiting_window) != nullptr ||
        exit_runtime.manager().get(surviving_window) == nullptr ||
        !exit_runtime.sync_pending()) return 63;
    exit_repaint.fail_apply = false;
    if (exit_runtime.retry_pending_removals() != 0U ||
        exit_runtime.sync_pending()) return 64;
    if (!exit_runtime.process_exit(92U)) return 65;
    return 0;
}

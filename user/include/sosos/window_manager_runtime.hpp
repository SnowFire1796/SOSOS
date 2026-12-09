#ifndef SOSOS_WINDOW_MANAGER_RUNTIME_HPP
#define SOSOS_WINDOW_MANAGER_RUNTIME_HPP

#include "sosos/window_manager.hpp"
#include "sosos/input_protocol.hpp"
#include "sosos/input_router.hpp"
#include <stdint.h>

namespace sosos::wm {

struct WindowInputEvent {
    Handle window;
    int32_t pointer_x;
    int32_t pointer_y;
    sosos::input::InputEvent event;
};

struct Backend {
    void* context;
    bool (*apply_window)(void*, const Window&, bool) noexcept;
    // Must be idempotent: process-exit cleanup can retry after a partial
    // backend failure, and an already-removed surface must count as success.
    bool (*remove_window)(void*, uint32_t, uint32_t) noexcept;
    bool (*deliver_input)(void*, uint32_t, const WindowInputEvent&) noexcept;
    bool (*request_close)(void*, uint32_t, Handle) noexcept;
};

class Runtime {
public:
    struct PendingRemoval {
        uint32_t owner_pid;
        uint32_t surface_id;
        uint8_t active;
        uint8_t reserved[7];
    };

    constexpr Runtime() noexcept
        : manager_{}, backend_{}, client_capture_{}, chrome_capture_{},
          pending_removals_{}, pointer_x_(0), pointer_y_(0), buttons_(0U),
          sync_pending_(false), initialized_(false) {}

    bool initialize(uint32_t width, uint32_t height, Backend backend) noexcept {
        if (backend.context == nullptr || backend.apply_window == nullptr ||
            backend.remove_window == nullptr || backend.deliver_input == nullptr ||
            backend.request_close == nullptr || !manager_.initialize(width, height))
            return false;
        backend_ = backend;
        client_capture_ = {};
        chrome_capture_ = {};
        for (PendingRemoval& pending : pending_removals_) pending = {};
        pointer_x_ = 0;
        pointer_y_ = 0;
        buttons_ = 0U;
        sync_pending_ = false;
        initialized_ = true;
        return true;
    }

    bool create_window(uint32_t owner_pid, uint32_t surface_id, Rect bounds,
                       uint32_t min_width, uint32_t min_height, uint32_t flags,
                       const char* title, Handle* output) noexcept {
        if (!initialized_) return false;
        if (!manager_.create(owner_pid, surface_id, bounds,
                min_width, min_height, flags, title, output)) {
            // A caller may have already reserved a compositor surface before
            // asking the policy manager to allocate its generation-checked
            // window handle. Do not leak that reservation on policy rejection.
            (void)remove_or_defer(owner_pid, surface_id);
            if (output != nullptr) *output = {};
            return false;
        }
        if (sync_all()) return true;
        (void)manager_.destroy(owner_pid, *output);
        (void)remove_or_defer(owner_pid, surface_id);
        *output = {};
        (void)sync_all();
        return false;
    }

    bool destroy_window(uint32_t owner_pid, Handle handle) noexcept {
        const Window* window = manager_.get(handle);
        if (!initialized_ || window == nullptr || window->owner_pid != owner_pid)
            return false;
        const uint32_t surface_id = window->surface_id;
        if (!backend_.remove_window(backend_.context, owner_pid, surface_id))
            return false;
        if (!manager_.destroy(owner_pid, handle)) return false;
        clear_capture(handle);
        // The requested window is already detached and removed from the
        // authoritative table. A failure to repaint an unrelated surviving
        // window must not turn a committed destroy into an ambiguous failure.
        (void)sync_all();
        return true;
    }

    bool process_exit(uint32_t owner_pid) noexcept {
        if (!initialized_ || owner_pid == 0U) return false;
        bool found = false;
        for (uint32_t i = 0U; i < kMaxWindows; ++i) {
            const Window* window = manager_.at(i);
            if (window == nullptr || window->owner_pid != owner_pid) continue;
            found = true;
            if (!backend_.remove_window(backend_.context, owner_pid,
                                        window->surface_id)) {
                // Keep the authoritative records and captures intact. Init or
                // the supervisor may retry cleanup; revoke_owner must never
                // discard the only record of a surface that may still exist.
                return false;
            }
        }
        const Window* client_window = manager_.get(client_capture_);
        const bool release_client_capture =
            client_window != nullptr && client_window->owner_pid == owner_pid;
        const Window* chrome_window = manager_.get(chrome_capture_);
        const bool release_chrome_capture =
            chrome_window != nullptr && chrome_window->owner_pid == owner_pid;
        // Process-exit cleanup is idempotent. A previous attempt may already
        // have removed every window while a later repaint or policy update
        // failed; that must not strand the dead client's authority record.
        if (!found) return true;
        if (!manager_.revoke_owner(owner_pid)) return false;
        if (release_client_capture) client_capture_ = {};
        if (release_chrome_capture) chrome_capture_ = {};
        if (release_client_capture || release_chrome_capture) buttons_ = 0U;
        // All of this owner's surfaces and policy records are now gone.
        // Leave unrelated repaint retries to the compositor loop.
        (void)sync_all();
        return true;
    }

    // Retry compositor/shared-memory cleanup that failed during a
    // pre-publication rollback. Keep the owner/surface pair until the backend
    // confirms removal; otherwise a transient IPC failure would orphan it.
    uint32_t retry_pending_removals() noexcept {
        if (!initialized_) return 0U;
        uint32_t remaining = 0U;
        for (PendingRemoval& pending : pending_removals_) {
            if (pending.active == 0U) continue;
            if (backend_.remove_window(backend_.context, pending.owner_pid,
                                       pending.surface_id)) {
                pending = {};
            } else {
                ++remaining;
            }
        }
        if (sync_pending_) (void)sync_all();
        return remaining;
    }

    uint32_t pending_removal_count() const noexcept {
        uint32_t count = 0U;
        for (const PendingRemoval& pending : pending_removals_)
            if (pending.active != 0U) ++count;
        return count;
    }

    bool sync_pending() const noexcept { return sync_pending_; }
    bool remove_surface_or_defer(uint32_t owner_pid,
                                 uint32_t surface_id) noexcept {
        if (!initialized_ || owner_pid <= 1U || surface_id == 0U) return false;
        return remove_or_defer(owner_pid, surface_id);
    }

    // The Window Manager's model is authoritative. A failed compositor IPC
    // must not turn an already-committed state change into a false failure:
    // callers would otherwise retry and apply the operation twice.
    bool resize_display(uint32_t width, uint32_t height) noexcept {
        if (!initialized_ || !manager_.resize_display(width, height)) return false;
        (void)sync_all();
        return true;
    }

    bool focus(Handle handle) noexcept {
        if (!initialized_ || !manager_.focus(handle)) return false;
        (void)sync_all();
        return true;
    }

    bool move_window(uint32_t owner_pid, Handle handle,
                     int32_t x, int32_t y) noexcept {
        if (!initialized_ || !manager_.move(owner_pid, handle, x, y)) return false;
        (void)sync_all();
        return true;
    }

    bool resize_window(uint32_t owner_pid, Handle handle,
                       uint32_t width, uint32_t height) noexcept {
        if (!initialized_ || !manager_.resize(owner_pid, handle, width, height))
            return false;
        (void)sync_all();
        return true;
    }

    bool minimize(uint32_t owner_pid, Handle handle) noexcept {
        if (!initialized_ || !manager_.minimize(owner_pid, handle)) return false;
        (void)sync_all();
        return true;
    }

    bool maximize(uint32_t owner_pid, Handle handle) noexcept {
        if (!initialized_ || !manager_.maximize(owner_pid, handle)) return false;
        (void)sync_all();
        return true;
    }

    bool restore(uint32_t owner_pid, Handle handle) noexcept {
        if (!initialized_ || !manager_.restore(owner_pid, handle)) return false;
        (void)sync_all();
        return true;
    }

    bool set_visible(uint32_t owner_pid, Handle handle, bool visible) noexcept {
        if (!initialized_ || !manager_.set_visible(owner_pid, handle, visible))
            return false;
        (void)sync_all();
        return true;
    }

    bool set_title(uint32_t owner_pid, Handle handle, const char* title) noexcept {
        if (!initialized_ || !manager_.set_title(owner_pid, handle, title))
            return false;
        (void)sync_one(handle);
        return true;
    }

    bool has_windows(uint32_t owner_pid) const noexcept {
        if (!initialized_ || owner_pid == 0U) return false;
        for (uint32_t i = 0U; i < kMaxWindows; ++i) {
            const Window* window = manager_.at(i);
            if (window != nullptr && window->owner_pid == owner_pid) return true;
        }
        return false;
    }

    bool handle_input(const sosos::input::InputEvent& event) noexcept {
        if (!initialized_ || !sosos::input::valid(event)) return false;
        if (event.type == sosos::input::EventType::Key) return dispatch_key(event);
        if (event.type == sosos::input::EventType::Mouse) return dispatch_mouse(event);
        return false;
    }

    // Input Service owns the authoritative pointer position. RoutedEvent
    // carries that absolute position because a newly started WM may not have
    // observed mouse deltas that occurred before its registration.
    bool handle_routed_input(const sosos::input::RoutedEvent& routed) noexcept {
        if (!initialized_ || !sosos::input::valid(routed.event) ||
            routed.pointer_x < 0 || routed.pointer_y < 0 ||
            static_cast<uint32_t>(routed.pointer_x) >= manager_.display_width() ||
            static_cast<uint32_t>(routed.pointer_y) >= manager_.display_height())
            return false;
        pointer_x_ = routed.pointer_x;
        pointer_y_ = routed.pointer_y;
        if (routed.event.type == sosos::input::EventType::Key)
            return dispatch_key(routed.event);
        if (routed.event.type == sosos::input::EventType::Mouse)
            return dispatch_mouse_at(routed.event);
        return false;
    }

    const Manager& manager() const noexcept { return manager_; }
    int32_t pointer_x() const noexcept { return pointer_x_; }
    int32_t pointer_y() const noexcept { return pointer_y_; }

private:
    Manager manager_;
    Backend backend_;
    Handle client_capture_;
    Handle chrome_capture_;
    PendingRemoval pending_removals_[kMaxWindows];
    int32_t pointer_x_;
    int32_t pointer_y_;
    uint8_t buttons_;
    bool sync_pending_;
    bool initialized_;

    bool remove_or_defer(uint32_t owner_pid, uint32_t surface_id) noexcept {
        if (backend_.remove_window(backend_.context, owner_pid, surface_id))
            return true;
        for (PendingRemoval& pending : pending_removals_) {
            if (pending.active != 0U) continue;
            pending = {owner_pid, surface_id, 1U, {0U, 0U, 0U, 0U, 0U, 0U, 0U}};
            return false;
        }
        return false;
    }

    bool sync_one(Handle handle) noexcept {
        const Window* window = manager_.get(handle);
        if (window == nullptr) return false;
        const Handle focused = manager_.focused();
        const bool is_focused = focused.slot == handle.slot &&
                                focused.generation == handle.generation;
        if (!backend_.apply_window(backend_.context, *window, is_focused)) {
            sync_pending_ = true;
            return false;
        }
        return true;
    }

    bool sync_all() noexcept {
        sync_pending_ = false;
        bool ok = true;
        for (uint32_t i = 0U; i < kMaxWindows; ++i) {
            const Window* window = manager_.at(i);
            if (window == nullptr) continue;
            const Handle handle{static_cast<uint16_t>(i), 0U, window->generation};
            if (!sync_one(handle)) ok = false;
        }
        return ok;
    }

    void clear_capture(Handle handle) noexcept {
        if (client_capture_.slot == handle.slot &&
            client_capture_.generation == handle.generation) client_capture_ = {};
        if (chrome_capture_.slot == handle.slot &&
            chrome_capture_.generation == handle.generation) chrome_capture_ = {};
    }

    bool dispatch_to(Handle handle, const sosos::input::InputEvent& event) noexcept {
        const Window* window = manager_.get(handle);
        if (window == nullptr) return false;
        const WindowInputEvent routed{handle, pointer_x_, pointer_y_, event};
        return backend_.deliver_input(backend_.context, window->owner_pid, routed);
    }

    bool dispatch_key(const sosos::input::InputEvent& event) noexcept {
        const Handle focused = manager_.focused();
        return manager_.get(focused) != nullptr && dispatch_to(focused, event);
    }

    bool dispatch_mouse(const sosos::input::InputEvent& event) noexcept {
        const int64_t next_x = static_cast<int64_t>(pointer_x_) + event.delta_x;
        const int64_t next_y = static_cast<int64_t>(pointer_y_) + event.delta_y;
        const int32_t max_x = static_cast<int32_t>(manager_.display_width() - 1U);
        const int32_t max_y = static_cast<int32_t>(manager_.display_height() - 1U);
        pointer_x_ = clamp_pointer(next_x, max_x);
        pointer_y_ = clamp_pointer(next_y, max_y);
        return dispatch_mouse_at(event);
    }

    bool dispatch_mouse_at(const sosos::input::InputEvent& event) noexcept {
        const uint8_t pressed = static_cast<uint8_t>(event.buttons &
                                      static_cast<uint8_t>(~buttons_));
        buttons_ = event.buttons;

        if (manager_.get(client_capture_) != nullptr) {
            const bool delivered = dispatch_to(client_capture_, event);
            if (buttons_ == 0U) client_capture_ = {};
            return delivered;
        }

        if (manager_.get(chrome_capture_) != nullptr) {
            const bool moved = manager_.pointer_move(pointer_x_, pointer_y_);
            if (moved) (void)sync_one(chrome_capture_);
            if (buttons_ == 0U) {
                (void)manager_.pointer_up();
                chrome_capture_ = {};
            }
            return moved;
        }

        if (pressed != 0U) {
            Handle hit{};
            const HitRegion region = manager_.hit_test(pointer_x_, pointer_y_, &hit);
            if (region == HitRegion::None) return false;
            if (region == HitRegion::Client) {
                if (!manager_.focus(hit)) return false;
                (void)sync_all();
                client_capture_ = hit;
                const bool delivered = dispatch_to(hit, event);
                if (buttons_ == 0U) client_capture_ = {};
                return delivered;
            }
            const Window* window = manager_.get(hit);
            // Any click on a managed window, including its titlebar and
            // chrome controls, must promote it before pointer capture.
            if (window == nullptr || !manager_.focus(hit)) return false;
            if (region == HitRegion::MinimizeButton)
                return minimize(window->owner_pid, hit);
            if (region == HitRegion::MaximizeButton)
                return (window->flags & Maximized) != 0U
                    ? restore(window->owner_pid, hit)
                    : maximize(window->owner_pid, hit);
            if (!manager_.pointer_down(pointer_x_, pointer_y_)) return false;
            const bool movable_title = region == HitRegion::TitleBar &&
                                       (window->flags & Movable) != 0U;
            const bool resizable_edge =
                static_cast<uint8_t>(region) >= static_cast<uint8_t>(HitRegion::ResizeLeft) &&
                static_cast<uint8_t>(region) <= static_cast<uint8_t>(HitRegion::ResizeBottomRight) &&
                (window->flags & Resizable) != 0U;
            if (movable_title || resizable_edge) chrome_capture_ = hit;
            (void)sync_all();
            if (manager_.take_close_request(hit))
                return backend_.request_close(backend_.context, window->owner_pid, hit);
            return true;
        }

        Handle hit{};
        const HitRegion region = manager_.hit_test(pointer_x_, pointer_y_, &hit);
        if (region == HitRegion::Client) return dispatch_to(hit, event);
        return false;
    }

    static int32_t clamp_pointer(int64_t value, int32_t maximum) noexcept {
        if (value < 0) return 0;
        if (value > maximum) return maximum;
        return static_cast<int32_t>(value);
    }
};

} // namespace sosos::wm

#endif

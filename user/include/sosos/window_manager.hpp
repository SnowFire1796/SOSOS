#ifndef SOSOS_WINDOW_MANAGER_HPP
#define SOSOS_WINDOW_MANAGER_HPP

#include <stdint.h>

namespace sosos::wm {

inline constexpr uint32_t kMaxWindows = 32U;
inline constexpr uint32_t kTitleBarHeight = 28U;
inline constexpr uint32_t kResizeBorder = 5U;
inline constexpr uint32_t kCloseButtonSize = 20U;
inline constexpr uint32_t kMaxTitleBytes = 48U;

struct Point { int32_t x; int32_t y; };
struct Rect { int32_t x; int32_t y; uint32_t width; uint32_t height; };
struct Handle { uint16_t slot; uint16_t reserved; uint32_t generation; };

enum WindowFlag : uint32_t {
    Movable = 1U << 0U,
    Resizable = 1U << 1U,
    Closable = 1U << 2U,
    Visible = 1U << 3U,
    Minimized = 1U << 4U,
    Maximized = 1U << 5U
};
inline constexpr uint32_t kCreationFlags = Movable | Resizable | Closable;
inline constexpr uint32_t kStateFlags = Visible | Minimized | Maximized;

enum class HitRegion : uint8_t {
    None, Client, TitleBar, CloseButton, ResizeLeft, ResizeRight,
    ResizeTop, ResizeBottom, ResizeTopLeft, ResizeTopRight,
    ResizeBottomLeft, ResizeBottomRight, MinimizeButton, MaximizeButton
};
enum class PointerAction : uint8_t { None, Move, Resize };

struct Window {
    uint32_t owner_pid;
    uint32_t surface_id;
    uint32_t generation;
    uint32_t z_order;
    Rect bounds;
    Rect restore_bounds;
    uint32_t min_width;
    uint32_t min_height;
    uint32_t flags;
    uint8_t active;
    uint8_t close_requested;
    uint8_t reserved[2];
    char title[kMaxTitleBytes];
};

constexpr bool valid_rect(const Rect& r) noexcept {
    return r.x >= 0 && r.y >= 0 && r.width != 0U && r.height > kTitleBarHeight &&
        static_cast<uint64_t>(static_cast<uint32_t>(r.x)) + r.width <= UINT32_MAX &&
        static_cast<uint64_t>(static_cast<uint32_t>(r.y)) + r.height <= UINT32_MAX;
}
constexpr bool contains(const Rect& r, int32_t x, int32_t y) noexcept {
    return x >= r.x && y >= r.y &&
        static_cast<uint64_t>(static_cast<uint32_t>(x - r.x)) < r.width &&
        static_cast<uint64_t>(static_cast<uint32_t>(y - r.y)) < r.height;
}
constexpr bool valid_handle(const Handle& handle) noexcept {
    return handle.slot < kMaxWindows && handle.reserved == 0U && handle.generation != 0U;
}

class Manager {
public:
    constexpr Manager() noexcept
        : windows_{}, width_(0U), height_(0U), next_generation_(1U),
          next_z_(1U), focused_slot_(kMaxWindows), pointer_action_(PointerAction::None),
          pointer_slot_(kMaxWindows), pointer_origin_{}, original_bounds_{},
          pointer_region_(HitRegion::None) {}

    bool initialize(uint32_t width, uint32_t height) noexcept {
        if (width < 320U || height < 240U || width > 4096U || height > 4096U)
            return false;
        for (Window& window : windows_) window = {};
        width_ = width;
        height_ = height;
        next_generation_ = 1U;
        next_z_ = 1U;
        focused_slot_ = kMaxWindows;
        cancel_pointer();
        return true;
    }

    bool create(uint32_t owner_pid, uint32_t surface_id, Rect bounds,
                uint32_t min_width, uint32_t min_height, uint32_t flags,
                const char* title, Handle* output) noexcept {
        if (!initialized() || owner_pid == 0U || surface_id == 0U || title == nullptr ||
            output == nullptr || !valid_rect(bounds) || min_width < 80U ||
            min_height <= kTitleBarHeight || min_width > bounds.width ||
            min_height > bounds.height ||
            (flags & ~kCreationFlags) != 0U || !inside_screen(bounds) ||
            find_owner_surface(owner_pid, surface_id) != nullptr)
            return false;
        uint32_t title_length = 0U;
        if (!valid_title(title, &title_length)) return false;

        uint32_t slot = 0U;
        while (slot < kMaxWindows && windows_[slot].active != 0U) ++slot;
        if (slot == kMaxWindows) return false;
        uint32_t generation = next_generation_++;
        if (generation == 0U) generation = next_generation_++;
        Window window{};
        window.owner_pid = owner_pid;
        window.surface_id = surface_id;
        window.generation = generation;
        window.z_order = allocate_z();
        window.bounds = bounds;
        window.restore_bounds = bounds;
        window.min_width = min_width;
        window.min_height = min_height;
        window.flags = flags | Visible;
        window.active = 1U;
        for (uint32_t i = 0U; i < title_length; ++i)
            window.title[i] = title[i];
        window.title[title_length] = '\0';
        windows_[slot] = window;
        *output = {static_cast<uint16_t>(slot), 0U, generation};
        (void)focus(*output);
        return true;
    }

    bool destroy(uint32_t owner_pid, Handle handle) noexcept {
        Window* window = owned(owner_pid, handle);
        if (window == nullptr) return false;
        const uint32_t slot = handle.slot;
        *window = {};
        if (focused_slot_ == slot) focused_slot_ = kMaxWindows;
        if (pointer_slot_ == slot) cancel_pointer();
        focus_topmost();
        return true;
    }

    bool set_visible(uint32_t owner_pid, Handle handle, bool visible) noexcept {
        Window* window = owned(owner_pid, handle);
        if (window == nullptr) return false;
        if (visible) {
            window->flags |= Visible;
            window->flags &= ~Minimized;
            (void)focus(handle);
        } else {
            window->flags &= ~Visible;
            if ((window->flags & Maximized) != 0U)
                window->bounds = clamp_rect(window->restore_bounds, window->min_width, window->min_height);
            window->flags &= ~Maximized;
            if (focused_slot_ == handle.slot) {
                focused_slot_ = kMaxWindows;
                focus_topmost();
            }
            if (pointer_slot_ == handle.slot) cancel_pointer();
        }
        return true;
    }

    bool minimize(uint32_t owner_pid, Handle handle) noexcept {
        Window* window = owned(owner_pid, handle);
        if (window == nullptr) return false;
        if ((window->flags & Maximized) != 0U)
            window->bounds = clamp_rect(window->restore_bounds, window->min_width, window->min_height);
        else
            window->restore_bounds = window->bounds;
        window->flags |= Minimized;
        window->flags &= ~Maximized;
        if (focused_slot_ == handle.slot) {
            focused_slot_ = kMaxWindows;
            focus_topmost();
        }
        if (pointer_slot_ == handle.slot) cancel_pointer();
        return true;
    }

    bool maximize(uint32_t owner_pid, Handle handle) noexcept {
        Window* window = owned(owner_pid, handle);
        if (window == nullptr || (window->flags & Visible) == 0U) return false;
        if ((window->flags & Maximized) == 0U) window->restore_bounds = window->bounds;
        window->bounds = {0, 0, width_, height_};
        window->flags |= Maximized;
        window->flags &= ~Minimized;
        (void)focus(handle);
        if (pointer_slot_ == handle.slot) cancel_pointer();
        return true;
    }

    bool restore(uint32_t owner_pid, Handle handle) noexcept {
        Window* window = owned(owner_pid, handle);
        if (window == nullptr) return false;
        if ((window->flags & Maximized) != 0U) {
            window->bounds = clamp_rect(window->restore_bounds, window->min_width,
                                        window->min_height);
            window->flags &= ~Maximized;
        }
        window->flags &= ~Minimized;
        window->flags |= Visible;
        (void)focus(handle);
        return true;
    }

    bool move(uint32_t owner_pid, Handle handle, int32_t x, int32_t y) noexcept {
        Window* window = owned(owner_pid, handle);
        if (window == nullptr || (window->flags & Movable) == 0U ||
            (window->flags & Maximized) != 0U) return false;
        Rect moved = window->bounds;
        moved.x = x;
        moved.y = y;
        moved = clamp_rect(moved, window->min_width, window->min_height);
        window->bounds = moved;
        return true;
    }

    bool resize(uint32_t owner_pid, Handle handle, uint32_t width,
                uint32_t height) noexcept {
        Window* window = owned(owner_pid, handle);
        if (window == nullptr || (window->flags & Resizable) == 0U ||
            (window->flags & Maximized) != 0U || width < window->min_width ||
            height < window->min_height || width > width_ || height > height_)
            return false;
        Rect resized = window->bounds;
        resized.width = width;
        resized.height = height;
        if (static_cast<uint64_t>(static_cast<uint32_t>(resized.x)) + width > width_)
            resized.x = static_cast<int32_t>(width_ - width);
        if (static_cast<uint64_t>(static_cast<uint32_t>(resized.y)) + height > height_)
            resized.y = static_cast<int32_t>(height_ - height);
        window->bounds = resized;
        return true;
    }

    // Reconcile all managed windows with a new display mode. Reject a mode
    // that cannot satisfy every active window's minimum size; do not silently
    // create geometries that extend beyond the framebuffer.
    bool resize_display(uint32_t width, uint32_t height) noexcept {
        if (width < 320U || height < 240U || width > 4096U || height > 4096U)
            return false;
        for (const Window& window : windows_) {
            if (window.active != 0U &&
                (window.min_width > width || window.min_height > height)) return false;
        }
        width_ = width;
        height_ = height;
        cancel_pointer();
        for (Window& window : windows_) {
            if (window.active == 0U) continue;
            window.restore_bounds = clamp_rect(window.restore_bounds,
                                                window.min_width, window.min_height);
            if ((window.flags & Maximized) != 0U)
                window.bounds = {0, 0, width_, height_};
            else
                window.bounds = clamp_rect(window.bounds, window.min_width,
                                           window.min_height);
        }
        return true;
    }

    // Process teardown is authoritative: a dead client must not leave windows,
    // focus, or an in-progress pointer operation behind.
    bool revoke_owner(uint32_t owner_pid) noexcept {
        if (owner_pid == 0U) return false;
        bool revoked = false;
        for (uint32_t i = 0U; i < kMaxWindows; ++i) {
            Window& window = windows_[i];
            if (window.active == 0U || window.owner_pid != owner_pid) continue;
            const Handle handle{static_cast<uint16_t>(i), 0U, window.generation};
            if (destroy(owner_pid, handle)) revoked = true;
        }
        return revoked;
    }

    bool set_title(uint32_t owner_pid, Handle handle, const char* title) noexcept {
        Window* window = owned(owner_pid, handle);
        if (window == nullptr || title == nullptr) return false;
        uint32_t length = 0U;
        if (!valid_title(title, &length)) return false;
        for (uint32_t i = 0U; i < kMaxTitleBytes; ++i) window->title[i] = '\0';
        for (uint32_t i = 0U; i < length; ++i) window->title[i] = title[i];
        return true;
    }

    bool focus(Handle handle) noexcept {
        Window* window = get_mutable(handle);
        if (window == nullptr || (window->flags & (Visible | Minimized)) != Visible)
            return false;
        window->z_order = allocate_z();
        focused_slot_ = handle.slot;
        return true;
    }

    const Window* get(Handle handle) const noexcept {
        if (!valid_handle(handle)) return nullptr;
        const Window& window = windows_[handle.slot];
        return window.active != 0U && window.generation == handle.generation ? &window : nullptr;
    }
    const Window* at(uint32_t slot) const noexcept {
        return slot < kMaxWindows && windows_[slot].active != 0U ? &windows_[slot] : nullptr;
    }
    Handle focused() const noexcept {
        if (focused_slot_ >= kMaxWindows) return {};
        const Window& window = windows_[focused_slot_];
        return window.active != 0U ? Handle{static_cast<uint16_t>(focused_slot_), 0U, window.generation} : Handle{};
    }
    uint32_t display_width() const noexcept { return width_; }
    uint32_t display_height() const noexcept { return height_; }

    HitRegion hit_test(int32_t x, int32_t y, Handle* output) const noexcept {
        if (output == nullptr || !initialized()) return HitRegion::None;
        const Window* best = nullptr;
        uint32_t best_slot = 0U;
        for (uint32_t i = 0U; i < kMaxWindows; ++i) {
            const Window& window = windows_[i];
            if (window.active == 0U ||
                (window.flags & (Visible | Minimized)) != Visible ||
                !contains(window.bounds, x, y)) continue;
            if (best == nullptr || window.z_order > best->z_order) {
                best = &window;
                best_slot = i;
            }
        }
        if (best == nullptr) return HitRegion::None;
        *output = {static_cast<uint16_t>(best_slot), 0U, best->generation};
        const uint32_t local_x = static_cast<uint32_t>(x - best->bounds.x);
        const uint32_t local_y = static_cast<uint32_t>(y - best->bounds.y);
        const bool left = local_x < kResizeBorder;
        const bool right = local_x >= best->bounds.width - kResizeBorder;
        const bool top = local_y < kResizeBorder;
        const bool bottom = local_y >= best->bounds.height - kResizeBorder;
        if ((best->flags & Resizable) != 0U) {
            if (top && left) return HitRegion::ResizeTopLeft;
            if (top && right) return HitRegion::ResizeTopRight;
            if (bottom && left) return HitRegion::ResizeBottomLeft;
            if (bottom && right) return HitRegion::ResizeBottomRight;
            if (left) return HitRegion::ResizeLeft;
            if (right) return HitRegion::ResizeRight;
            if (top) return HitRegion::ResizeTop;
            if (bottom) return HitRegion::ResizeBottom;
        }
        if (local_y < kTitleBarHeight) {
            if ((best->flags & Closable) != 0U &&
                local_x >= best->bounds.width - kCloseButtonSize - 4U &&
                local_x < best->bounds.width - 4U) return HitRegion::CloseButton;
            if (local_x >= best->bounds.width - 48U &&
                local_x < best->bounds.width - 28U) return HitRegion::MaximizeButton;
            if (local_x >= best->bounds.width - 72U &&
                local_x < best->bounds.width - 52U) return HitRegion::MinimizeButton;
            return HitRegion::TitleBar;
        }
        return HitRegion::Client;
    }

    bool pointer_down(int32_t x, int32_t y) noexcept {
        if (pointer_action_ != PointerAction::None) return false;
        Handle handle{};
        const HitRegion region = hit_test(x, y, &handle);
        if (region == HitRegion::None || !focus(handle)) return false;
        Window* window = get_mutable(handle);
        if (window == nullptr) return false;
        if (region == HitRegion::CloseButton) {
            window->close_requested = 1U;
            return true;
        }
        if (region == HitRegion::MinimizeButton)
            return minimize(window->owner_pid, handle);
        if (region == HitRegion::MaximizeButton) {
            if ((window->flags & Maximized) != 0U)
                return restore(window->owner_pid, handle);
            return maximize(window->owner_pid, handle);
        }
        if (region == HitRegion::TitleBar && (window->flags & Movable) != 0U) {
            pointer_action_ = PointerAction::Move;
        } else if (region >= HitRegion::ResizeLeft && region <= HitRegion::ResizeBottomRight &&
                   (window->flags & Resizable) != 0U) {
            pointer_action_ = PointerAction::Resize;
        } else {
            return true;
        }
        pointer_slot_ = handle.slot;
        pointer_origin_ = {x, y};
        original_bounds_ = window->bounds;
        pointer_region_ = region;
        return true;
    }

    bool pointer_move(int32_t x, int32_t y) noexcept {
        if (pointer_action_ == PointerAction::None || pointer_slot_ >= kMaxWindows)
            return false;
        Window& window = windows_[pointer_slot_];
        if (window.active == 0U) { cancel_pointer(); return false; }
        const int64_t dx = static_cast<int64_t>(x) - pointer_origin_.x;
        const int64_t dy = static_cast<int64_t>(y) - pointer_origin_.y;
        if (pointer_action_ == PointerAction::Move) {
            Rect moved = original_bounds_;
            moved.x = clamp_i32(static_cast<int64_t>(original_bounds_.x) + dx);
            moved.y = clamp_i32(static_cast<int64_t>(original_bounds_.y) + dy);
            window.bounds = clamp_rect(moved, window.min_width, window.min_height);
            return true;
        }
        const int64_t left = original_bounds_.x;
        const int64_t top = original_bounds_.y;
        const int64_t right = left + original_bounds_.width;
        const int64_t bottom = top + original_bounds_.height;
        int64_t new_left = left, new_top = top, new_right = right, new_bottom = bottom;
        if (pointer_region_ == HitRegion::ResizeLeft ||
            pointer_region_ == HitRegion::ResizeTopLeft ||
            pointer_region_ == HitRegion::ResizeBottomLeft) new_left += dx;
        if (pointer_region_ == HitRegion::ResizeRight ||
            pointer_region_ == HitRegion::ResizeTopRight ||
            pointer_region_ == HitRegion::ResizeBottomRight) new_right += dx;
        if (pointer_region_ == HitRegion::ResizeTop ||
            pointer_region_ == HitRegion::ResizeTopLeft ||
            pointer_region_ == HitRegion::ResizeTopRight) new_top += dy;
        if (pointer_region_ == HitRegion::ResizeBottom ||
            pointer_region_ == HitRegion::ResizeBottomLeft ||
            pointer_region_ == HitRegion::ResizeBottomRight) new_bottom += dy;
        if (new_right - new_left < window.min_width) {
            if (new_left != left) new_left = new_right - window.min_width;
            else new_right = new_left + window.min_width;
        }
        if (new_bottom - new_top < window.min_height) {
            if (new_top != top) new_top = new_bottom - window.min_height;
            else new_bottom = new_top + window.min_height;
        }
        new_left = clamp_i64(new_left, 0, static_cast<int64_t>(width_) - window.min_width);
        new_top = clamp_i64(new_top, 0, static_cast<int64_t>(height_) - window.min_height);
        new_right = clamp_i64(new_right, new_left + window.min_width, width_);
        new_bottom = clamp_i64(new_bottom, new_top + window.min_height, height_);
        window.bounds = {static_cast<int32_t>(new_left), static_cast<int32_t>(new_top),
                         static_cast<uint32_t>(new_right - new_left),
                         static_cast<uint32_t>(new_bottom - new_top)};
        return true;
    }

    bool pointer_up() noexcept {
        if (pointer_action_ == PointerAction::None) return false;
        cancel_pointer();
        return true;
    }

    bool take_close_request(Handle handle) noexcept {
        Window* window = get_mutable(handle);
        if (window == nullptr || window->close_requested == 0U) return false;
        window->close_requested = 0U;
        return true;
    }

private:
    Window windows_[kMaxWindows];
    uint32_t width_, height_, next_generation_, next_z_;
    uint32_t focused_slot_;
    PointerAction pointer_action_;
    uint32_t pointer_slot_;
    Point pointer_origin_;
    Rect original_bounds_;
    HitRegion pointer_region_;

    static bool valid_title(const char* text, uint32_t* byte_length) noexcept {
        if (text == nullptr || byte_length == nullptr) return false;
        uint32_t offset = 0U;
        while (offset < kMaxTitleBytes && text[offset] != '\0') {
            const uint8_t lead = static_cast<uint8_t>(text[offset]);
            if (lead < 0x20U || lead == 0x7FU) return false;
            uint32_t count = 0U;
            uint32_t codepoint = 0U;
            if (lead <= 0x7FU) {
                count = 1U;
                codepoint = lead;
            } else if (lead >= 0xC2U && lead <= 0xDFU) {
                count = 2U;
                codepoint = lead & 0x1FU;
            } else if (lead >= 0xE0U && lead <= 0xEFU) {
                count = 3U;
                codepoint = lead & 0x0FU;
            } else if (lead >= 0xF0U && lead <= 0xF4U) {
                count = 4U;
                codepoint = lead & 0x07U;
            } else {
                return false;
            }
            if (offset + count >= kMaxTitleBytes) return false;
            for (uint32_t i = 1U; i < count; ++i) {
                const uint8_t continuation = static_cast<uint8_t>(text[offset + i]);
                if (continuation == 0U || (continuation & 0xC0U) != 0x80U)
                    return false;
                codepoint = (codepoint << 6U) | (continuation & 0x3FU);
            }
            if ((count == 2U && codepoint < 0x80U) ||
                (count == 3U && codepoint < 0x800U) ||
                (count == 4U && codepoint < 0x10000U) ||
                (codepoint >= 0xD800U && codepoint <= 0xDFFFU) ||
                codepoint > 0x10FFFFU ||
                (codepoint >= 0x80U && codepoint <= 0x9FU) ||
                codepoint == 0x2028U || codepoint == 0x2029U)
                return false;
            offset += count;
        }
        if (offset == 0U || offset >= kMaxTitleBytes) return false;
        *byte_length = offset;
        return true;
    }

    bool initialized() const noexcept { return width_ != 0U && height_ != 0U; }
    bool inside_screen(const Rect& r) const noexcept {
        return static_cast<uint64_t>(static_cast<uint32_t>(r.x)) + r.width <= width_ &&
               static_cast<uint64_t>(static_cast<uint32_t>(r.y)) + r.height <= height_;
    }
    Window* get_mutable(Handle handle) noexcept {
        if (!valid_handle(handle)) return nullptr;
        Window& window = windows_[handle.slot];
        return window.active != 0U && window.generation == handle.generation ? &window : nullptr;
    }
    Window* owned(uint32_t owner_pid, Handle handle) noexcept {
        Window* window = get_mutable(handle);
        return window != nullptr && window->owner_pid == owner_pid ? window : nullptr;
    }
    Window* find_owner_surface(uint32_t owner_pid, uint32_t surface_id) noexcept {
        for (Window& window : windows_)
            if (window.active != 0U && window.owner_pid == owner_pid &&
                window.surface_id == surface_id) return &window;
        return nullptr;
    }
    uint32_t allocate_z() noexcept {
        if (next_z_ == UINT32_MAX) {
            uint32_t ordered[kMaxWindows]{};
            uint32_t count = 0U;
            for (uint32_t i = 0U; i < kMaxWindows; ++i)
                if (windows_[i].active != 0U) ordered[count++] = i;
            for (uint32_t i = 1U; i < count; ++i) {
                const uint32_t value = ordered[i];
                uint32_t j = i;
                while (j > 0U && windows_[ordered[j - 1U]].z_order >
                                      windows_[value].z_order) {
                    ordered[j] = ordered[j - 1U];
                    --j;
                }
                ordered[j] = value;
            }
            next_z_ = 1U;
            for (uint32_t i = 0U; i < count; ++i)
                windows_[ordered[i]].z_order = next_z_++;
        }
        return next_z_++;
    }
    void focus_topmost() noexcept {
        uint32_t best = kMaxWindows;
        uint32_t best_z = 0U;
        for (uint32_t i = 0U; i < kMaxWindows; ++i) {
            const Window& window = windows_[i];
            if (window.active != 0U &&
                (window.flags & (Visible | Minimized)) == Visible &&
                (best == kMaxWindows || window.z_order > best_z)) {
                best = i;
                best_z = window.z_order;
            }
        }
        focused_slot_ = best;
    }
    void cancel_pointer() noexcept {
        pointer_action_ = PointerAction::None;
        pointer_slot_ = kMaxWindows;
        pointer_origin_ = {};
        original_bounds_ = {};
        pointer_region_ = HitRegion::None;
    }
    static int32_t clamp_i32(int64_t value) noexcept {
        if (value < INT32_MIN) return INT32_MIN;
        if (value > INT32_MAX) return INT32_MAX;
        return static_cast<int32_t>(value);
    }
    static int64_t clamp_i64(int64_t value, int64_t minimum, int64_t maximum) noexcept {
        return value < minimum ? minimum : (value > maximum ? maximum : value);
    }
    Rect clamp_rect(Rect r, uint32_t min_width, uint32_t min_height) const noexcept {
        const uint32_t max_width = width_ < r.width ? width_ : r.width;
        const uint32_t max_height = height_ < r.height ? height_ : r.height;
        r.width = max_width < min_width ? min_width : max_width;
        r.height = max_height < min_height ? min_height : max_height;
        const int32_t max_x = static_cast<int32_t>(width_ - r.width);
        const int32_t max_y = static_cast<int32_t>(height_ - r.height);
        r.x = static_cast<int32_t>(clamp_i64(r.x, 0, max_x));
        r.y = static_cast<int32_t>(clamp_i64(r.y, 0, max_y));
        return r;
    }
};

} // namespace sosos::wm

#endif

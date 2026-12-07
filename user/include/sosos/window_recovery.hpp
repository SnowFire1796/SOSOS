#ifndef SOSOS_WINDOW_RECOVERY_HPP
#define SOSOS_WINDOW_RECOVERY_HPP

#include "sosos/window_manager_runtime.hpp"
#include <stdint.h>

namespace sosos::wm {

struct WindowCheckpoint {
    uint32_t application_id;
    uint32_t old_surface_id;
    Rect restore_bounds;
    uint32_t min_width;
    uint32_t min_height;
    uint32_t creation_flags;
    uint32_t state_flags;
    char title[kMaxTitleBytes];
};

struct RecoveryOperations {
    void* context;
    bool (*resolve_surface)(void*, uint32_t, uint32_t*) noexcept;
    void (*release_surface)(void*, uint32_t) noexcept;
};

class RecoveryJournal {
public:
    RecoveryJournal() noexcept : records_{}, count_(0U), application_id_(0U) {}

    bool capture(const Manager& manager, uint32_t owner_pid,
                 uint32_t application_id) noexcept {
        if (owner_pid <= 1U || application_id == 0U) return false;
        WindowCheckpoint candidate[kMaxWindows]{};
        uint32_t count = 0U;
        for (uint32_t i = 0U; i < kMaxWindows; ++i) {
            const Window* window = manager.at(i);
            if (window == nullptr || window->owner_pid != owner_pid) continue;
            WindowCheckpoint& record = candidate[count++];
            record.application_id = application_id;
            record.old_surface_id = window->surface_id;
            record.restore_bounds = (window->flags & (Minimized | Maximized)) != 0U
                ? window->restore_bounds : window->bounds;
            record.min_width = window->min_width;
            record.min_height = window->min_height;
            record.creation_flags = window->flags & kCreationFlags;
            record.state_flags = window->flags & kStateFlags;
            copy_title(record.title, window->title);
        }
        if (count == 0U) return false;
        for (uint32_t i = 0U; i < kMaxWindows; ++i) records_[i] = candidate[i];
        count_ = count;
        application_id_ = application_id;
        return true;
    }

    bool restore(Runtime& runtime, uint32_t new_owner_pid,
                 uint32_t application_id, const RecoveryOperations& ops) noexcept {
        if (count_ == 0U || application_id == 0U ||
            application_id != application_id_ || new_owner_pid <= 1U ||
            ops.context == nullptr || ops.resolve_surface == nullptr ||
            ops.release_surface == nullptr) return false;
        Handle created[kMaxWindows]{};
        uint32_t surfaces[kMaxWindows]{};
        uint32_t restored = 0U;
        for (uint32_t i = 0U; i < count_; ++i) {
            const WindowCheckpoint& record = records_[i];
            uint32_t surface = 0U;
            if (!ops.resolve_surface(ops.context, record.old_surface_id, &surface) ||
                surface == 0U) {
                rollback(runtime, new_owner_pid, ops, created, surfaces, restored);
                return false;
            }
            surfaces[restored] = surface;
            if (!runtime.create_window(new_owner_pid, surface, record.restore_bounds,
                    record.min_width, record.min_height, record.creation_flags,
                    record.title, &created[restored])) {
                ops.release_surface(ops.context, surface);
                rollback(runtime, new_owner_pid, ops, created, surfaces, restored);
                return false;
            }
            ++restored;
            bool ok = true;
            if ((record.state_flags & Minimized) != 0U)
                ok = runtime.minimize(new_owner_pid, created[restored - 1U]);
            else if ((record.state_flags & Maximized) != 0U)
                ok = runtime.maximize(new_owner_pid, created[restored - 1U]);
            else if ((record.state_flags & Visible) == 0U)
                ok = runtime.set_visible(new_owner_pid, created[restored - 1U], false);
            if (!ok) {
                rollback(runtime, new_owner_pid, ops, created, surfaces, restored);
                return false;
            }
        }
        clear();
        return true;
    }

    void clear() noexcept {
        for (uint32_t i = 0U; i < kMaxWindows; ++i) records_[i] = {};
        count_ = 0U;
        application_id_ = 0U;
    }

    uint32_t count() const noexcept { return count_; }
    uint32_t application_id() const noexcept { return application_id_; }
    const WindowCheckpoint* at(uint32_t index) const noexcept {
        return index < count_ ? &records_[index] : nullptr;
    }

private:
    WindowCheckpoint records_[kMaxWindows];
    uint32_t count_;
    uint32_t application_id_;

    static void copy_title(char* out, const char* in) noexcept {
        uint32_t i = 0U;
        while (i + 1U < kMaxTitleBytes && in[i] != '\0') {
            out[i] = in[i]; ++i;
        }
        out[i] = '\0';
    }

    static void rollback(Runtime& runtime, uint32_t owner,
                         const RecoveryOperations& ops,
                         Handle* handles, uint32_t* surfaces,
                         uint32_t count) noexcept {
        while (count != 0U) {
            --count;
            if (runtime.destroy_window(owner, handles[count]))
                ops.release_surface(ops.context, surfaces[count]);
        }
    }
};

} // namespace sosos::wm
#endif

#ifndef SOSOS_DESKTOP_SHELL_HPP
#define SOSOS_DESKTOP_SHELL_HPP

#include <stdint.h>

namespace sosos::shell {

inline constexpr uint32_t kMaxWorkspaces = 8U;
inline constexpr uint32_t kMaxManagedWindows = 32U;
inline constexpr uint32_t kMaxPinnedApps = 16U;
inline constexpr uint32_t kWorkspaceNameBytes = 24U;

struct WindowRef {
    uint16_t slot;
    uint16_t reserved;
    uint32_t generation;
};
struct Workspace {
    char name[kWorkspaceNameBytes];
    uint32_t generation;
    uint8_t active;
    uint8_t reserved[3];
};
struct ManagedWindow {
    WindowRef handle;
    uint32_t owner_pid;
    uint32_t app_id;
    uint32_t workspace_mask;
    uint8_t active;
    uint8_t pinned_to_all_workspaces;
    uint8_t reserved[2];
};
enum class PanelEdge : uint8_t { Top, Bottom, Left, Right, Floating };
struct PanelConfig {
    PanelEdge edge;
    uint8_t visible;
    uint8_t auto_hide;
    uint8_t reserved;
    uint16_t thickness;
    uint16_t display_id;
};

constexpr bool valid_window_ref(WindowRef ref) noexcept {
    return ref.slot < kMaxManagedWindows && ref.reserved == 0U &&
           ref.generation != 0U;
}
constexpr uint32_t workspace_bit(uint32_t index) noexcept {
    return index < kMaxWorkspaces ? (1U << index) : 0U;
}

class DesktopState {
public:
    constexpr DesktopState() noexcept
        : workspaces_{}, windows_{}, pinned_apps_{}, workspace_count_(0U),
          active_workspace_(0U), pinned_count_(0U), next_generation_(1U),
          panel_{PanelEdge::Bottom, 1U, 0U, 0U, 42U, 0U},
          show_all_workspaces_(false) {}

    bool initialize() noexcept {
        for (Workspace& workspace : workspaces_) workspace = {};
        for (ManagedWindow& window : windows_) window = {};
        for (uint32_t& app : pinned_apps_) app = 0U;
        workspace_count_ = 1U;
        active_workspace_ = 0U;
        pinned_count_ = 0U;
        next_generation_ = 1U;
        show_all_workspaces_ = false;
        workspaces_[0].active = 1U;
        return set_name(0U, "Workspace 1");
    }

    bool create_workspace(const char* name, uint32_t* index_out) noexcept {
        if (index_out == nullptr || !valid_name(name) ||
            workspace_count_ >= kMaxWorkspaces || find_name(name) >= 0)
            return false;
        const uint32_t index = workspace_count_++;
        workspaces_[index] = {};
        workspaces_[index].active = 1U;
        workspaces_[index].generation = next_generation_++;
        if (next_generation_ == 0U) next_generation_ = 1U;
        if (!copy_name(workspaces_[index].name, name)) {
            workspaces_[index] = {};
            --workspace_count_;
            return false;
        }
        *index_out = index;
        return true;
    }

    bool rename_workspace(uint32_t index, const char* name) noexcept {
        if (!valid_workspace(index) || !valid_name(name)) return false;
        const int32_t duplicate = find_name(name);
        if (duplicate >= 0 && static_cast<uint32_t>(duplicate) != index) return false;
        return set_name(index, name);
    }

    bool remove_workspace(uint32_t index) noexcept {
        if (!valid_workspace(index) || workspace_count_ <= 1U) return false;
        const uint32_t target = index == 0U ? 1U : index - 1U;
        for (ManagedWindow& window : windows_) {
            if (window.active == 0U) continue;
            const uint32_t removed_bit = workspace_bit(index);
            const bool belonged_to_removed =
                (window.workspace_mask & removed_bit) != 0U;
            const uint32_t lower_mask = removed_bit - 1U;
            const uint32_t lower = window.workspace_mask & lower_mask;
            const uint32_t upper = window.workspace_mask >> (index + 1U);
            window.workspace_mask = lower | (upper << index);
            const uint32_t target_after = index == 0U ? 0U : index - 1U;
            if (belonged_to_removed)
                window.workspace_mask |= workspace_bit(target_after);
            if (window.pinned_to_all_workspaces != 0U)
                window.workspace_mask = (1U << (workspace_count_ - 1U)) - 1U;
            if (window.workspace_mask == 0U)
                window.workspace_mask = workspace_bit(target_after);
        }
        if (active_workspace_ == index) active_workspace_ = target;
        else if (active_workspace_ > index) --active_workspace_;
        for (uint32_t i = index; i + 1U < workspace_count_; ++i)
            workspaces_[i] = workspaces_[i + 1U];
        workspaces_[workspace_count_ - 1U] = {};
        --workspace_count_;
        return true;
    }

    bool switch_workspace(uint32_t index) noexcept {
        if (!valid_workspace(index)) return false;
        active_workspace_ = index;
        return true;
    }

    bool register_window(WindowRef handle, uint32_t owner_pid,
                         uint32_t app_id) noexcept {
        if (!valid_window_ref(handle) || owner_pid == 0U || app_id == 0U ||
            find_window(handle) != nullptr) return false;
        for (ManagedWindow& window : windows_) {
            if (window.active != 0U) continue;
            window = {handle, owner_pid, app_id,
                      workspace_bit(active_workspace_), 1U, 0U, {0U, 0U}};
            return true;
        }
        return false;
    }

    bool unregister_window(WindowRef handle, uint32_t owner_pid) noexcept {
        ManagedWindow* window = find_window(handle);
        if (window == nullptr || window->owner_pid != owner_pid) return false;
        *window = {};
        return true;
    }

    bool move_window_to_workspace(WindowRef handle, uint32_t owner_pid,
                                  uint32_t workspace) noexcept {
        ManagedWindow* window = find_window(handle);
        if (window == nullptr || window->owner_pid != owner_pid ||
            !valid_workspace(workspace)) return false;
        window->workspace_mask = workspace_bit(workspace);
        window->pinned_to_all_workspaces = 0U;
        return true;
    }

    bool set_window_on_all_workspaces(WindowRef handle, uint32_t owner_pid,
                                      bool enabled) noexcept {
        ManagedWindow* window = find_window(handle);
        if (window == nullptr || window->owner_pid != owner_pid) return false;
        window->pinned_to_all_workspaces = enabled ? 1U : 0U;
        if (enabled) window->workspace_mask =
            (1U << workspace_count_) - 1U;
        else window->workspace_mask = workspace_bit(active_workspace_);
        return true;
    }

    bool add_pinned_app(uint32_t app_id) noexcept {
        if (app_id == 0U || is_pinned(app_id) || pinned_count_ >= kMaxPinnedApps)
            return false;
        pinned_apps_[pinned_count_++] = app_id;
        return true;
    }
    bool remove_pinned_app(uint32_t app_id) noexcept {
        for (uint32_t i = 0U; i < pinned_count_; ++i) {
            if (pinned_apps_[i] != app_id) continue;
            for (uint32_t j = i; j + 1U < pinned_count_; ++j)
                pinned_apps_[j] = pinned_apps_[j + 1U];
            pinned_apps_[--pinned_count_] = 0U;
            return true;
        }
        return false;
    }
    bool move_pinned_app(uint32_t app_id, uint32_t new_index) noexcept {
        if (new_index >= pinned_count_) return false;
        uint32_t old_index = pinned_count_;
        for (uint32_t i = 0U; i < pinned_count_; ++i)
            if (pinned_apps_[i] == app_id) { old_index = i; break; }
        if (old_index == pinned_count_) return false;
        const uint32_t value = pinned_apps_[old_index];
        if (old_index < new_index) {
            for (uint32_t i = old_index; i < new_index; ++i)
                pinned_apps_[i] = pinned_apps_[i + 1U];
        } else if (old_index > new_index) {
            for (uint32_t i = old_index; i > new_index; --i)
                pinned_apps_[i] = pinned_apps_[i - 1U];
        }
        pinned_apps_[new_index] = value;
        return true;
    }

    bool configure_panel(PanelConfig config) noexcept {
        if (static_cast<uint8_t>(config.edge) >
                static_cast<uint8_t>(PanelEdge::Floating) ||
            config.visible > 1U || config.auto_hide > 1U ||
            config.thickness < 20U || config.thickness > 160U)
            return false;
        panel_ = config;
        return true;
    }

    void set_show_all_workspaces(bool enabled) noexcept {
        show_all_workspaces_ = enabled;
    }
    bool window_visible_on_active_workspace(WindowRef handle) const noexcept {
        const ManagedWindow* window = find_window_const(handle);
        if (window == nullptr) return false;
        return show_all_workspaces_ ||
            window->pinned_to_all_workspaces != 0U ||
            (window->workspace_mask & workspace_bit(active_workspace_)) != 0U;
    }

    uint32_t workspace_count() const noexcept { return workspace_count_; }
    uint32_t active_workspace() const noexcept { return active_workspace_; }
    uint32_t pinned_count() const noexcept { return pinned_count_; }
    uint32_t pinned_app(uint32_t index) const noexcept {
        return index < pinned_count_ ? pinned_apps_[index] : 0U;
    }
    const Workspace* workspace(uint32_t index) const noexcept {
        return valid_workspace(index) ? &workspaces_[index] : nullptr;
    }
    const ManagedWindow* window(WindowRef handle) const noexcept {
        return find_window_const(handle);
    }
    const PanelConfig& panel() const noexcept { return panel_; }

private:
    Workspace workspaces_[kMaxWorkspaces];
    ManagedWindow windows_[kMaxManagedWindows];
    uint32_t pinned_apps_[kMaxPinnedApps];
    uint32_t workspace_count_;
    uint32_t active_workspace_;
    uint32_t pinned_count_;
    uint32_t next_generation_;
    PanelConfig panel_;
    bool show_all_workspaces_;

    bool valid_workspace(uint32_t index) const noexcept {
        return index < workspace_count_ && workspaces_[index].active != 0U;
    }
    static bool valid_name(const char* name) noexcept {
        if (name == nullptr || name[0] == '\0') return false;
        uint32_t i = 0U;
        while (name[i] != '\0' && i < kWorkspaceNameBytes) ++i;
        return i > 0U && i < kWorkspaceNameBytes;
    }
    static bool copy_name(char* out, const char* name) noexcept {
        if (out == nullptr || !valid_name(name)) return false;
        uint32_t i = 0U;
        while (name[i] != '\0') { out[i] = name[i]; ++i; }
        out[i] = '\0';
        return true;
    }
    bool set_name(uint32_t index, const char* name) noexcept {
        char candidate[kWorkspaceNameBytes]{};
        if (!copy_name(candidate, name)) return false;
        for (uint32_t i = 0U; i < kWorkspaceNameBytes; ++i)
            workspaces_[index].name[i] = candidate[i];
        return true;
    }
    int32_t find_name(const char* name) const noexcept {
        for (uint32_t i = 0U; i < workspace_count_; ++i) {
            uint32_t j = 0U;
            while (workspaces_[i].name[j] != '\0' && name[j] != '\0' &&
                   workspaces_[i].name[j] == name[j]) ++j;
            if (workspaces_[i].name[j] == '\0' && name[j] == '\0')
                return static_cast<int32_t>(i);
        }
        return -1;
    }
    bool is_pinned(uint32_t app_id) const noexcept {
        for (uint32_t i = 0U; i < pinned_count_; ++i)
            if (pinned_apps_[i] == app_id) return true;
        return false;
    }
    ManagedWindow* find_window(WindowRef handle) noexcept {
        if (!valid_window_ref(handle)) return nullptr;
        for (ManagedWindow& window : windows_) {
            if (window.active != 0U && window.handle.slot == handle.slot &&
                window.handle.generation == handle.generation &&
                window.handle.reserved == handle.reserved) return &window;
        }
        return nullptr;
    }
    const ManagedWindow* find_window_const(WindowRef handle) const noexcept {
        if (!valid_window_ref(handle)) return nullptr;
        for (const ManagedWindow& window : windows_) {
            if (window.active != 0U && window.handle.slot == handle.slot &&
                window.handle.generation == handle.generation &&
                window.handle.reserved == handle.reserved) return &window;
        }
        return nullptr;
    }
};

} // namespace sosos::shell
#endif

#ifndef SOSOS_WINDOW_MANAGER_AUTHORITY_HPP
#define SOSOS_WINDOW_MANAGER_AUTHORITY_HPP

#include <stdint.h>
#include "sosos/window_manager.hpp"

namespace sosos::wm {

inline constexpr uint32_t kAuthorityMaxClients = 32U;
inline constexpr uint32_t kAuthorityMaxWindowsPerClient = 8U;

enum class ControlOperation : uint16_t {
    Create = 80U, Destroy = 81U, Focus = 82U, Move = 83U,
    Resize = 84U, Minimize = 85U, Maximize = 86U, Restore = 87U,
    SetTitle = 88U, SetVisible = 89U, CloseReply = 90U
};

struct ControlRequest {
    uint32_t version;
    uint16_t operation;
    uint16_t flags;
    uint64_t session_id;
    uint32_t session_generation;
    uint32_t client_pid;
    uint32_t surface_id;
    uint32_t reserved;
    Handle window;
    Rect bounds;
    uint32_t window_flags;
    uint32_t min_width;
    uint32_t min_height;
    char title[kMaxTitleBytes];
};

struct ClientRecord {
    uint32_t pid;
    uint32_t session_generation;
    uint32_t live_windows;
    uint8_t active;
    uint8_t reserved[3];
};

class Authority {
public:
    constexpr Authority() noexcept
        : manager_pid_(0U), session_id_(0U), session_generation_(0U),
          active_(false), clients_{} {}

    bool bind(uint32_t manager_pid, uint64_t session_id,
              uint32_t session_generation) noexcept {
        if (manager_pid <= 1U || session_id == 0U || session_generation == 0U)
            return false;
        if (active_) return false;
        manager_pid_ = manager_pid;
        session_id_ = session_id;
        session_generation_ = session_generation;
        active_ = true;
        for (ClientRecord& client : clients_) client = {};
        return true;
    }

    bool authorize_manager(uint32_t sender_pid, uint64_t session_id,
                           uint32_t generation) const noexcept {
        return active_ && sender_pid == manager_pid_ &&
               session_id == session_id_ && generation == session_generation_;
    }

    bool register_client(uint32_t sender_pid, uint32_t client_pid,
                         uint64_t session_id, uint32_t generation) noexcept {
        if (!authorize_manager(sender_pid, session_id, generation) ||
            client_pid <= 1U || client_pid == manager_pid_ ||
            find(client_pid) != nullptr) return false;
        uint32_t slot = 0U;
        while (slot < kAuthorityMaxClients && clients_[slot].active != 0U) ++slot;
        if (slot == kAuthorityMaxClients) return false;
        clients_[slot] = {client_pid, generation, 0U, 1U, {0U, 0U, 0U}};
        return true;
    }

    bool authorize_client(uint32_t sender_pid, uint32_t claimed_pid,
                          uint64_t session_id, uint32_t generation) const noexcept {
        if (!authorize_manager(manager_pid_, session_id, generation) ||
            sender_pid == 0U || sender_pid != claimed_pid) return false;
        const ClientRecord* client = find(sender_pid);
        return client != nullptr && client->session_generation == generation;
    }

    bool note_window_created(uint32_t sender_pid, uint32_t client_pid,
                             uint64_t session_id, uint32_t generation) noexcept {
        if (!authorize_manager(sender_pid, session_id, generation)) return false;
        ClientRecord* client = find(client_pid);
        if (client == nullptr || client->session_generation != generation ||
            client->live_windows >= kAuthorityMaxWindowsPerClient) return false;
        ++client->live_windows;
        return true;
    }

    bool note_window_destroyed(uint32_t sender_pid, uint32_t client_pid,
                               uint64_t session_id, uint32_t generation) noexcept {
        if (!authorize_manager(sender_pid, session_id, generation)) return false;
        ClientRecord* client = find(client_pid);
        if (client == nullptr || client->session_generation != generation ||
            client->live_windows == 0U) return false;
        --client->live_windows;
        return true;
    }

    bool unregister_client(uint32_t sender_pid, uint32_t client_pid,
                           uint64_t session_id, uint32_t generation) noexcept {
        if (!authorize_manager(sender_pid, session_id, generation)) return false;
        ClientRecord* client = find(client_pid);
        if (client == nullptr) return false;
        *client = {};
        return true;
    }

    bool client_exited(uint32_t client_pid) noexcept {
        ClientRecord* client = find(client_pid);
        if (client == nullptr) return false;
        *client = {};
        return true;
    }

    void revoke() noexcept {
        active_ = false;
        manager_pid_ = 0U;
        session_id_ = 0U;
        session_generation_ = 0U;
        for (ClientRecord& client : clients_) client = {};
    }

    uint32_t manager_pid() const noexcept { return active_ ? manager_pid_ : 0U; }
    const ClientRecord* client(uint32_t pid) const noexcept { return find(pid); }

private:
    uint32_t manager_pid_;
    uint64_t session_id_;
    uint32_t session_generation_;
    bool active_;
    ClientRecord clients_[kAuthorityMaxClients];

    ClientRecord* find(uint32_t pid) noexcept {
        for (ClientRecord& client : clients_)
            if (client.active != 0U && client.pid == pid) return &client;
        return nullptr;
    }
    const ClientRecord* find(uint32_t pid) const noexcept {
        for (const ClientRecord& client : clients_)
            if (client.active != 0U && client.pid == pid) return &client;
        return nullptr;
    }
};

constexpr bool valid_control_request(const ControlRequest& request) noexcept {
    if (request.version != 1U || request.session_id == 0U ||
        request.session_generation == 0U || request.client_pid <= 1U ||
        request.reserved != 0U || request.flags != 0U) return false;
    switch (static_cast<ControlOperation>(request.operation)) {
    case ControlOperation::Create:
        return request.surface_id != 0U && valid_rect(request.bounds) &&
               request.min_width >= 80U && request.min_height > kTitleBarHeight &&
               request.min_width <= request.bounds.width &&
               request.min_height <= request.bounds.height &&
               (request.window_flags & ~kCreationFlags) == 0U;
    case ControlOperation::Destroy:
    case ControlOperation::Focus:
    case ControlOperation::Minimize:
    case ControlOperation::Maximize:
    case ControlOperation::Restore:
    case ControlOperation::SetVisible:
    case ControlOperation::CloseReply:
        return valid_handle(request.window);
    case ControlOperation::Move:
        return valid_handle(request.window) && request.bounds.x >= 0 &&
               request.bounds.y >= 0;
    case ControlOperation::Resize:
        return valid_handle(request.window) && request.bounds.width != 0U &&
               request.bounds.height > kTitleBarHeight;
    case ControlOperation::SetTitle:
        if (!valid_handle(request.window)) return false;
        for (uint32_t i = 0U; i < sizeof(request.title); ++i)
            if (request.title[i] == '\0') return i != 0U;
        return false;
    default:
        return false;
    }
}

} // namespace sosos::wm
#endif

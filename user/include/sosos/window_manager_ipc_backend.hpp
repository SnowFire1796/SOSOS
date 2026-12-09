#ifndef SOSOS_WINDOW_MANAGER_IPC_BACKEND_HPP
#define SOSOS_WINDOW_MANAGER_IPC_BACKEND_HPP

#include "sosos/runtime.hpp"
#include "sosos/desktop_protocol.hpp"
#include "sosos/window_manager_dispatcher.hpp"
#include "sosos/vmm_paging.hpp"
#include <stdint.h>

namespace sosos::wm {

inline constexpr uint32_t kIpcBackendMaxSurfaces = sosos::desktop::kMaxClients;
inline constexpr uint64_t kWmSurfaceLocalBase =
    64ULL * 1024ULL * 1024ULL * 1024ULL + 768ULL * 1024ULL * 1024ULL;
inline constexpr uint64_t kSurfacePermissions =
    sosos::vmm::kUser | sosos::vmm::kWritable | sosos::vmm::kNoExecute;

struct IpcSurfaceRecord {
    uint32_t owner_pid;
    uint32_t slot;
    uint32_t width;
    uint32_t height;
    uint64_t shared_handle;
    uint64_t local_base;
    uint64_t client_base;
    uint8_t active;
    uint8_t attached;
    uint8_t focused;
    uint8_t reserved[5];
};

// Production Ring 3 backend for the dispatcher. It is intentionally bounded:
// one shared-memory allocation and one Display slot per live window. The
// compositor remains the only process that maps client buffers for display.
class IpcBackend {
public:
    constexpr IpcBackend() noexcept
        : manager_pid_(0U), display_pid_(0U), display_requests_(0U),
          display_response_(0U), next_request_id_(0xB000U), records_{} {}

    bool initialize(uint32_t manager_pid, uint32_t display_pid,
                    uint64_t display_requests,
                    uint64_t display_response) noexcept {
        if (manager_pid <= 1U || display_pid <= 1U || manager_pid == display_pid ||
            display_requests == 0U || display_response == 0U) return false;
        manager_pid_ = manager_pid;
        display_pid_ = display_pid;
        display_requests_ = display_requests;
        display_response_ = display_response;
        if (!sosos::user::ipc_transfer(display_response_, display_pid_,
                                       1U).ok()) {
            manager_pid_ = 0U;
            display_pid_ = 0U;
            display_requests_ = 0U;
            display_response_ = 0U;
            return false;
        }
        for (IpcSurfaceRecord& record : records_) record = {};
        return true;
    }

    bool adopt_surface(uint32_t owner_pid, uint32_t slot,
                       uint32_t width, uint32_t height,
                       uint64_t shared_handle, uint64_t local_base) noexcept {
        if (manager_pid_ <= 1U || owner_pid <= 1U || slot >= kIpcBackendMaxSurfaces ||
            width == 0U || height == 0U || shared_handle == 0U ||
            local_base == 0U || records_[slot].active != 0U) return false;
        const uint64_t client_base = sosos::desktop::kClientSurfaceBase +
            static_cast<uint64_t>(slot) * sosos::desktop::kSurfaceStrideBytes;
        records_[slot] = {owner_pid, slot, width, height, shared_handle,
            local_base, client_base, 1U, 1U, 0U,
            {0U, 0U, 0U, 0U, 0U}};
        return true;
    }

    DispatcherBackend dispatcher_backend() noexcept {
        return {this, create_surface_adapter, remove_surface_adapter,
            apply_window_adapter, damage_surface_adapter, resize_surface_adapter,
            supports_resize_adapter, send_event_adapter,
            send_reply_adapter};
    }

    const IpcSurfaceRecord* surface(uint32_t surface_id) const noexcept {
        if (surface_id == 0U) return nullptr;
        const uint32_t slot = surface_id - 1U;
        if (slot >= kIpcBackendMaxSurfaces || records_[slot].active == 0U)
            return nullptr;
        return &records_[slot];
    }

private:
    uint32_t manager_pid_;
    uint32_t display_pid_;
    uint64_t display_requests_;
    uint64_t display_response_;
    uint32_t next_request_id_;
    IpcSurfaceRecord records_[kIpcBackendMaxSurfaces];

    uint32_t take_request_id() noexcept {
        uint32_t result = next_request_id_++;
        if (result == 0U) result = next_request_id_++;
        if (next_request_id_ == 0U) next_request_id_ = 0xB000U;
        return result;
    }

    template <typename Request>
    bool transact(const Request& request, uint16_t operation,
                  sosos::desktop::DisplayReply* output) noexcept {
        if (output == nullptr || display_requests_ == 0U ||
            display_response_ == 0U) return false;
        const uint32_t request_id = request.header.request_id;
        if (!sosos::user::ipc_send_timed(display_requests_, &request,
                static_cast<uint32_t>(sizeof(request)), 100U).ok()) return false;
        for (uint32_t attempt = 0U; attempt < 8U; ++attempt) {
            sosos::desktop::DisplayReply reply{};
            const auto received = sosos::user::ipc_receive_timed(
                display_response_, &reply, static_cast<uint32_t>(sizeof(reply)), 1000U);
            // A timed receive failure is a real timeout, not an unrelated
            // packet. Retrying it 100 times could pin the Window Manager in
            // one Display transaction for an unbounded-looking interval.
            if (!received.ok()) return false;
            if (received.value != static_cast<int64_t>(sizeof(reply))) {
                (void)sosos::user::yield();
                continue;
            }
            if (reply.header.version != sosos::service::kProtocolVersion ||
                reply.header.service != static_cast<uint16_t>(
                    sosos::service::Service::Display) ||
                reply.header.operation != operation ||
                reply.header.request_id != request_id ||
                reply.header.payload_bytes != sizeof(reply) -
                    sizeof(sosos::service::MessageHeader)) continue;
            *output = reply;
            return reply.status == 0 && reply.header.status == 0;
        }
        return false;
    }

    bool cancel_reservation(uint32_t slot) noexcept {
        // Cancellation is idempotent in Display. Retry with fresh request IDs
        // because a lost acknowledgement must not strand a reserved slot.
        for (uint32_t attempt = 0U; attempt < 3U; ++attempt) {
            sosos::desktop::DisplayControl request{};
            request.header = {sosos::service::kProtocolVersion,
                static_cast<uint16_t>(sosos::service::Service::Display),
                static_cast<uint16_t>(sosos::desktop::DisplayOperation::Cancel),
                take_request_id(),
                static_cast<uint32_t>(sizeof(request) -
                    sizeof(sosos::service::MessageHeader)), 0};
            request.response_endpoint = display_response_;
            request.slot = slot;
            sosos::desktop::DisplayReply reply{};
            if (transact(request, request.header.operation, &reply)) return true;
            (void)sosos::user::yield();
        }
        return false;
    }

    bool create_surface(uint32_t owner_pid, const Rect& bounds,
                        SurfaceLease* lease) noexcept {
        if (lease == nullptr || owner_pid <= 1U || owner_pid == manager_pid_ ||
            bounds.x < 0 || bounds.y < 0 || bounds.width == 0U ||
            bounds.height <= kTitleBarHeight || bounds.width > 1920U ||
            bounds.height > 1080U) return false;
        const uint64_t pixels = static_cast<uint64_t>(bounds.width) * bounds.height;
        const uint64_t bytes = pixels * sizeof(uint32_t);
        const uint64_t page_count64 = (bytes + 4095ULL) / 4096ULL;
        if (page_count64 == 0U || page_count64 > 2048U ||
            bytes > sosos::desktop::kSurfaceStrideBytes) return false;

        sosos::desktop::DisplayReserve reserve{};
        reserve.header = {sosos::service::kProtocolVersion,
            static_cast<uint16_t>(sosos::service::Service::Display),
            static_cast<uint16_t>(sosos::desktop::DisplayOperation::Reserve),
            take_request_id(),
            static_cast<uint32_t>(sizeof(reserve) -
                sizeof(sosos::service::MessageHeader)), 0};
        reserve.response_endpoint = display_response_;
        reserve.width = bounds.width;
        reserve.height = bounds.height;
        reserve.stride = bounds.width;
        reserve.x = bounds.x;
        reserve.y = bounds.y;
        sosos::desktop::DisplayReply reserved{};
        if (!transact(reserve, reserve.header.operation, &reserved)) return false;
        if (reserved.slot >= kIpcBackendMaxSurfaces) {
            (void)cancel_reservation(reserved.slot);
            return false;
        }
        if (reserved.mapping_base == 0U || records_[reserved.slot].active != 0U) {
            (void)cancel_reservation(reserved.slot);
            return false;
        }

        const uint32_t slot = reserved.slot;
        const uint32_t pages = static_cast<uint32_t>(page_count64);
        const uint64_t local_base = kWmSurfaceLocalBase +
            static_cast<uint64_t>(slot) * sosos::desktop::kSurfaceStrideBytes;
        const uint64_t client_base = sosos::desktop::kClientSurfaceBase +
            static_cast<uint64_t>(slot) * sosos::desktop::kSurfaceStrideBytes;
        const auto created = sosos::user::shared_create(pages);
        if (!created.ok() || created.value == 0) {
            if (cancel_reservation(slot)) return false;
            // Keep a reservation-only record so the dispatcher can defer
            // cleanup through Runtime instead of permanently losing the slot.
            records_[slot] = {owner_pid, slot, bounds.width, bounds.height,
                0U, 0U, client_base, 1U, 1U, 0U,
                {0U, 0U, 0U, 0U, 0U}};
            *lease = {slot + 1U, 0U, 0U, client_base};
            return true;
        }
        const uint64_t shared_handle = static_cast<uint64_t>(created.value);
        const bool mapped = sosos::user::shared_map(shared_handle, 0U,
            local_base, kSurfacePermissions).ok();
        const bool display_granted = mapped &&
            sosos::user::shared_grant(shared_handle, display_pid_).ok();
        const bool client_granted = display_granted &&
            sosos::user::shared_grant(shared_handle, owner_pid).ok();
        if (!client_granted) {
            const bool cancelled = cancel_reservation(slot);
            const bool revoked = sosos::user::shared_revoke(shared_handle).ok();
            if (cancelled && revoked) return false;
            records_[slot] = {owner_pid, slot, bounds.width, bounds.height,
                revoked ? 0U : shared_handle, revoked ? 0U : local_base,
                client_base, 1U, 1U, 0U,
                {0U, 0U, 0U, 0U, 0U}};
            *lease = {slot + 1U, 0U,
                revoked ? 0U : shared_handle, client_base};
            return true;
        }

        sosos::desktop::DisplayAttach attach{};
        attach.header = {sosos::service::kProtocolVersion,
            static_cast<uint16_t>(sosos::service::Service::Display),
            static_cast<uint16_t>(sosos::desktop::DisplayOperation::Attach),
            take_request_id(),
            static_cast<uint32_t>(sizeof(attach) -
                sizeof(sosos::service::MessageHeader)), 0};
        attach.response_endpoint = display_response_;
        attach.slot = slot;
        attach.width = bounds.width;
        attach.height = bounds.height;
        attach.stride = bounds.width;
        attach.shared_handle = shared_handle;
        attach.mapping_base = reserved.mapping_base;
        sosos::desktop::DisplayReply attached{};
        if (!transact(attach, attach.header.operation, &attached)) {
            const bool cancelled = cancel_reservation(slot);
            const bool revoked = cancelled &&
                sosos::user::shared_revoke(shared_handle).ok();
            if (revoked) return false;
            // The Attach result is ambiguous after a timeout: Display may
            // already own a live mapping. Preserve the lease and let Runtime
            // either complete the first Move or enqueue a Detach retry.
            records_[slot] = {owner_pid, slot, bounds.width, bounds.height,
                shared_handle, local_base, client_base, 1U, 1U, 0U,
                {0U, 0U, 0U, 0U, 0U}};
            *lease = {slot + 1U, 0U, shared_handle, client_base};
            return true;
        }

        records_[slot] = {owner_pid, slot, bounds.width, bounds.height,
            shared_handle, local_base, client_base, 1U, 1U, 0U,
            {0U, 0U, 0U, 0U, 0U}};
        *lease = {slot + 1U, 0U, shared_handle, client_base};
        return true;
    }

    bool remove_surface(uint32_t owner_pid, uint32_t surface_id) noexcept {
        if (surface_id == 0U) return false;
        const uint32_t slot = surface_id - 1U;
        if (slot >= kIpcBackendMaxSurfaces) return false;
        IpcSurfaceRecord& record = records_[slot];
        if (record.active == 0U) return true;
        if (record.owner_pid != owner_pid) return false;
        if (record.attached != 0U) {
            sosos::desktop::DisplayControl detach{};
            detach.header = {sosos::service::kProtocolVersion,
                static_cast<uint16_t>(sosos::service::Service::Display),
                static_cast<uint16_t>(sosos::desktop::DisplayOperation::Detach),
                take_request_id(),
                static_cast<uint32_t>(sizeof(detach) -
                    sizeof(sosos::service::MessageHeader)), 0};
            detach.response_endpoint = display_response_;
            detach.slot = slot;
            sosos::desktop::DisplayReply reply{};
            if (!transact(detach, detach.header.operation, &reply)) return false;
            record.attached = 0U;
        }
        if (record.shared_handle != 0U &&
            !sosos::user::shared_revoke(record.shared_handle).ok()) return false;
        record = {};
        return true;
    }

    bool apply_window(const Window& window, bool focused) noexcept {
        if (window.surface_id == 0U) return false;
        const uint32_t slot = window.surface_id - 1U;
        if (slot >= kIpcBackendMaxSurfaces) return false;
        IpcSurfaceRecord& record = records_[slot];
        if (record.active == 0U || record.owner_pid != window.owner_pid ||
            record.width != window.bounds.width ||
            record.height != window.bounds.height) return false;
        sosos::desktop::DisplayControl move{};
        move.header = {sosos::service::kProtocolVersion,
            static_cast<uint16_t>(sosos::service::Service::Display),
            static_cast<uint16_t>(sosos::desktop::DisplayOperation::Move),
            take_request_id(),
            static_cast<uint32_t>(sizeof(move) -
                sizeof(sosos::service::MessageHeader)), 0};
        move.response_endpoint = display_response_;
        move.slot = slot;
        move.x = window.bounds.x;
        move.y = window.bounds.y;
        sosos::desktop::DisplayReply reply{};
        if (!transact(move, move.header.operation, &reply)) return false;
        if (!focused) {
            record.focused = 0U;
            return true;
        }
        if (record.focused != 0U) return true;
        sosos::desktop::DisplayControl raise{};
        raise.header = {sosos::service::kProtocolVersion,
            static_cast<uint16_t>(sosos::service::Service::Display),
            static_cast<uint16_t>(sosos::desktop::DisplayOperation::Raise),
            take_request_id(),
            static_cast<uint32_t>(sizeof(raise) -
                sizeof(sosos::service::MessageHeader)), 0};
        raise.response_endpoint = display_response_;
        raise.slot = slot;
        if (!transact(raise, raise.header.operation, &reply)) return false;
        record.focused = 1U;
        return true;
    }

    bool damage_surface(uint32_t owner_pid, uint32_t surface_id) noexcept {
        if (surface_id == 0U) return false;
        const uint32_t slot = surface_id - 1U;
        if (slot >= kIpcBackendMaxSurfaces) return false;
        const IpcSurfaceRecord& record = records_[slot];
        if (record.active == 0U || record.attached == 0U ||
            record.owner_pid != owner_pid) return false;
        sosos::desktop::DisplayControl damage{};
        damage.header = {sosos::service::kProtocolVersion,
            static_cast<uint16_t>(sosos::service::Service::Display),
            static_cast<uint16_t>(sosos::desktop::DisplayOperation::Damage),
            take_request_id(),
            static_cast<uint32_t>(sizeof(damage) -
                sizeof(sosos::service::MessageHeader)), 0};
        damage.response_endpoint = display_response_;
        damage.slot = slot;
        sosos::desktop::DisplayReply reply{};
        return transact(damage, damage.header.operation, &reply);
    }

    bool supports_resize() const noexcept { return false; }

    bool resize_surface(uint32_t, uint32_t, uint32_t,
                        uint32_t) noexcept {
        // A live resize must replace the shared buffer and notify the client
        // with its new mapping lease. Until that transaction is implemented,
        // reject it without mutating WM geometry or compositor state.
        return false;
    }

    bool send_event(uint32_t, uint64_t endpoint,
                    const ClientEvent& event) noexcept {
        return endpoint != 0U && sosos::user::ipc_send_timed(endpoint, &event,
            static_cast<uint32_t>(sizeof(event)), 100U).ok();
    }

    bool send_reply(uint64_t endpoint,
                    const ControlReply& reply) noexcept {
        return endpoint != 0U && sosos::user::ipc_send_timed(endpoint, &reply,
            static_cast<uint32_t>(sizeof(reply)), 100U).ok();
    }

    static bool create_surface_adapter(void* context, uint32_t owner_pid,
            const Rect& bounds, SurfaceLease* lease) noexcept {
        return static_cast<IpcBackend*>(context)->create_surface(
            owner_pid, bounds, lease);
    }

    static bool remove_surface_adapter(void* context, uint32_t owner_pid,
            uint32_t surface_id) noexcept {
        return static_cast<IpcBackend*>(context)->remove_surface(
            owner_pid, surface_id);
    }

    static bool apply_window_adapter(void* context, const Window& window,
                                     bool focused) noexcept {
        return static_cast<IpcBackend*>(context)->apply_window(window, focused);
    }

    static bool damage_surface_adapter(void* context, uint32_t owner_pid,
            uint32_t surface_id) noexcept {
        return static_cast<IpcBackend*>(context)->damage_surface(
            owner_pid, surface_id);
    }

    static bool resize_surface_adapter(void* context, uint32_t owner_pid,
            uint32_t surface_id, uint32_t width, uint32_t height) noexcept {
        return static_cast<IpcBackend*>(context)->resize_surface(
            owner_pid, surface_id, width, height);
    }

    static bool supports_resize_adapter(void* context) noexcept {
        return static_cast<IpcBackend*>(context)->supports_resize();
    }

    static bool send_event_adapter(void* context, uint32_t owner_pid,
            uint64_t endpoint, const ClientEvent& event) noexcept {
        return static_cast<IpcBackend*>(context)->send_event(
            owner_pid, endpoint, event);
    }

    static bool send_reply_adapter(void* context, uint64_t endpoint,
            const ControlReply& reply) noexcept {
        return static_cast<IpcBackend*>(context)->send_reply(endpoint, reply);
    }
};

} // namespace sosos::wm

#endif

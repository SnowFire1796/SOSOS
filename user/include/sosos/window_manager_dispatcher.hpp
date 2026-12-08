#ifndef SOSOS_WINDOW_MANAGER_DISPATCHER_HPP
#define SOSOS_WINDOW_MANAGER_DISPATCHER_HPP

#include "sosos/window_manager_authority.hpp"
#include "sosos/window_manager_runtime.hpp"
#include "sosos/window_recovery.hpp"
#include "sosos/input_router.hpp"
#include "sosos/runtime.hpp"
#include <stdint.h>

namespace sosos::wm {

enum class DispatcherOperation : uint16_t {
    RegisterClient = static_cast<uint16_t>(service::Operation::Register),
    UnregisterClient = static_cast<uint16_t>(service::Operation::Heartbeat),
    Create = static_cast<uint16_t>(ControlOperation::Create),
    Destroy = static_cast<uint16_t>(ControlOperation::Destroy),
    Focus = static_cast<uint16_t>(ControlOperation::Focus),
    Move = static_cast<uint16_t>(ControlOperation::Move),
    Resize = static_cast<uint16_t>(ControlOperation::Resize),
    Minimize = static_cast<uint16_t>(ControlOperation::Minimize),
    Maximize = static_cast<uint16_t>(ControlOperation::Maximize),
    Restore = static_cast<uint16_t>(ControlOperation::Restore),
    SetTitle = static_cast<uint16_t>(ControlOperation::SetTitle),
    SetVisible = static_cast<uint16_t>(ControlOperation::SetVisible),
    CloseReply = static_cast<uint16_t>(ControlOperation::CloseReply),
    Damage = static_cast<uint16_t>(ControlOperation::Damage)
};

enum class ClientEventKind : uint16_t { Input = 1U, CloseRequest = 2U };

struct ClientHello {
    ControlHeader control;
    uint32_t application_id;
    uint32_t reserved;
    uint64_t response_endpoint;
    uint64_t event_endpoint;
};

struct CreateWindowRequest {
    ControlHeader control;
    Rect bounds;
    uint32_t min_width;
    uint32_t min_height;
    uint32_t window_flags;
};

struct StateRequest {
    ControlHeader control;
    Handle window;
    uint32_t value;
};

struct SurfaceLease {
    uint32_t surface_id;
    uint32_t reserved;
    uint64_t shared_handle;
    uint64_t client_mapping_base;
};

struct ControlReply {
    ControlHeader control;
    Handle window;
    uint32_t surface_id;
    uint64_t shared_handle;
    uint64_t client_mapping_base;
};

struct ClientEvent {
    Handle window;
    int32_t pointer_x;
    int32_t pointer_y;
    ClientEventKind kind;
    uint16_t reserved;
    sosos::input::InputEvent input;
};

static_assert(sizeof(ClientHello) <= 64U);
static_assert(sizeof(CreateWindowRequest) <= 64U);
static_assert(sizeof(StateRequest) <= 64U);
static_assert(sizeof(ControlReply) <= 64U);
static_assert(sizeof(ClientEvent) <= 64U);

struct DispatcherBackend {
    void* context;
    bool (*create_surface)(void*, uint32_t, const Rect&, SurfaceLease*) noexcept;
    bool (*remove_surface)(void*, uint32_t, uint32_t) noexcept;
    bool (*apply_window)(void*, const Window&, bool) noexcept;
    bool (*damage_surface)(void*, uint32_t, uint32_t) noexcept;
    bool (*resize_surface)(void*, uint32_t, uint32_t, uint32_t, uint32_t) noexcept;
    bool (*supports_resize)(void*) noexcept;
    bool (*send_event)(void*, uint32_t, uint64_t, const ClientEvent&) noexcept;
    bool (*send_reply)(void*, uint64_t, const ControlReply&) noexcept;
};

struct DispatcherClient {
    uint32_t pid;
    uint32_t application_id;
    uint64_t response_endpoint;
    uint64_t event_endpoint;
    uint8_t active;
    uint8_t exit_checkpoint_attempted;
    uint8_t reserved[6];
};

class Dispatcher {
public:
    constexpr Dispatcher() noexcept
        : authority_{}, runtime_{}, backend_{}, clients_{}, manager_pid_(0U),
          input_pid_(0U), session_id_(0U), session_generation_(0U),
          internal_surface_id_(0U), internal_window_{}, recovery_storage_{},
          recovery_enabled_(false), recovery_saves_(0U), recovery_restores_(0U),
          initialized_(false) {}

    bool initialize(uint32_t manager_pid, uint64_t session_id,
                    uint32_t session_generation, uint32_t input_pid,
                    uint32_t width, uint32_t height,
                    DispatcherBackend backend) noexcept {
        if (initialized_ || manager_pid <= 1U || input_pid <= 1U ||
            manager_pid == input_pid || session_id == 0U ||
            session_generation == 0U || backend.context == nullptr ||
            backend.create_surface == nullptr || backend.remove_surface == nullptr ||
            backend.apply_window == nullptr || backend.damage_surface == nullptr ||
            backend.resize_surface == nullptr || backend.supports_resize == nullptr ||
            backend.send_event == nullptr ||
            backend.send_reply == nullptr) return false;
        backend_ = backend;
        manager_pid_ = manager_pid;
        input_pid_ = input_pid;
        session_id_ = session_id;
        session_generation_ = session_generation;
        if (!authority_.bind(manager_pid, session_id, session_generation)) return false;
        const Backend runtime_backend{this, apply_window_adapter,
            remove_window_adapter, deliver_input_adapter, request_close_adapter};
        if (!runtime_.initialize(width, height, runtime_backend)) {
            authority_.revoke();
            manager_pid_ = 0U;
            input_pid_ = 0U;
            return false;
        }
        initialized_ = true;
        return true;
    }

    bool configure_recovery(const RecoveryStorage& storage) noexcept {
        if (storage.context == nullptr || storage.read == nullptr ||
            storage.write == nullptr || storage.select_application == nullptr)
            return false;
        for (const DispatcherClient& client : clients_)
            if (client.active != 0U && client.application_id != 0U) return false;
        recovery_storage_ = storage;
        recovery_enabled_ = true;
        return true;
    }

    bool create_internal_window(uint32_t process_pid, const Rect& bounds,
                                uint32_t min_width, uint32_t min_height,
                                uint32_t flags, const char* title,
                                Handle* output) noexcept {
        if (!initialized_ || process_pid != manager_pid_ ||
            output == nullptr || internal_window_.generation != 0U ||
            (((flags & Resizable) != 0U) && !backend_.supports_resize(backend_.context)))
            return false;
        if (!runtime_.create_window(process_pid, internal_surface_id_, bounds,
                min_width, min_height, flags, title, output)) return false;
        internal_window_ = *output;
        return true;
    }

    bool set_internal_surface_id(uint32_t process_pid,
                                 uint32_t surface_id) noexcept {
        if (!initialized_ || process_pid != manager_pid_ ||
            surface_id == 0U || internal_surface_id_ != 0U) return false;
        internal_surface_id_ = surface_id;
        return true;
    }

    bool destroy_internal_window(uint32_t process_pid,
                                 Handle window) noexcept {
        if (!initialized_ || process_pid != manager_pid_ ||
            !runtime_.destroy_window(process_pid, window)) return false;
        if (internal_window_.slot == window.slot &&
            internal_window_.generation == window.generation) internal_window_ = {};
        return true;
    }

    bool register_internal_client(uint32_t process_pid,
                                  uint64_t response_endpoint,
                                  uint64_t event_endpoint) noexcept {
        if (!initialized_ || process_pid != manager_pid_ ||
            response_endpoint == 0U || event_endpoint == 0U ||
            response_endpoint == event_endpoint ||
            find_client(process_pid) != nullptr) return false;
        for (DispatcherClient& client : clients_) {
            if (client.active != 0U) continue;
            client = {process_pid, 0U, response_endpoint, event_endpoint,
                1U, 0U, {0U, 0U, 0U, 0U, 0U, 0U}};
            return true;
        }
        return false;
    }

    bool handle_request(uint32_t sender_pid, const void* packet,
                       uint32_t packet_bytes) noexcept {
        if (!initialized_ || sender_pid <= 1U || packet == nullptr ||
            packet_bytes < sizeof(ControlHeader) || packet_bytes > 64U) return false;
        (void)runtime_.retry_pending_removals();
        ControlHeader control{};
        copy_bytes(&control, packet, static_cast<uint32_t>(sizeof(control)));
        const uint16_t operation = control.message.operation;
        if (!valid_control_header(control, operation) ||
            control.session_id != session_id_ ||
            control.session_generation != session_generation_ ||
            static_cast<uint64_t>(control.message.payload_bytes) +
                sizeof(service::MessageHeader) != packet_bytes) return false;

        if (operation == static_cast<uint16_t>(DispatcherOperation::RegisterClient))
            return register_client(sender_pid, packet, packet_bytes, control);
        if (operation == static_cast<uint16_t>(DispatcherOperation::UnregisterClient))
            return unregister_client(sender_pid, packet_bytes, control);

        DispatcherClient* client = find_client(sender_pid);
        if (client == nullptr ||
            !authority_.authorize_client(sender_pid, sender_pid,
                control.session_id, control.session_generation)) return false;

        if (operation == static_cast<uint16_t>(DispatcherOperation::Create)) {
            // Always terminate a synchronous Create request with a reply.
            // Silent policy/compositor failures otherwise strand Ring 3 clients.
            if (packet_bytes != sizeof(CreateWindowRequest)) {
                (void)send_status(*client, control, -1);
                return false;
            }
            const bool created = create_window(sender_pid, packet, packet_bytes,
                control, *client);
            if (!created) (void)send_status(*client, control, -1);
            return created;
        }
        if (operation == static_cast<uint16_t>(DispatcherOperation::Destroy) ||
            operation == static_cast<uint16_t>(DispatcherOperation::Focus) ||
            operation == static_cast<uint16_t>(DispatcherOperation::Minimize) ||
            operation == static_cast<uint16_t>(DispatcherOperation::Maximize) ||
            operation == static_cast<uint16_t>(DispatcherOperation::Restore) ||
            operation == static_cast<uint16_t>(DispatcherOperation::Damage)) {
            if (packet_bytes != sizeof(WindowRequest)) {
                (void)send_status(*client, control, -1);
                return false;
            }
            WindowRequest request{};
            copy_bytes(&request, packet, static_cast<uint32_t>(sizeof(request)));
            const auto op = static_cast<ControlOperation>(operation);
            if (!valid_window_request(request, op) ||
                !owns_window(sender_pid, request.window)) {
                (void)send_status(*client, control, -1);
                return false;
            }
            const bool changed = dispatch_window_operation(sender_pid,
                request.window, op, *client, control);
            if (changed && op != ControlOperation::Focus &&
                op != ControlOperation::Damage)
                (void)persist_checkpoint(*client, sender_pid);
            return changed;
        }
        if (operation == static_cast<uint16_t>(DispatcherOperation::Move) ||
            operation == static_cast<uint16_t>(DispatcherOperation::Resize)) {
            if (packet_bytes != sizeof(GeometryRequest)) {
                (void)send_status(*client, control, -1);
                return false;
            }
            GeometryRequest request{};
            copy_bytes(&request, packet, static_cast<uint32_t>(sizeof(request)));
            const auto op = static_cast<ControlOperation>(operation);
            if (!valid_geometry_request(request, op) ||
                !owns_window(sender_pid, request.window)) {
                (void)send_status(*client, control, -1);
                return false;
            }
            bool changed = false;
            if (op == ControlOperation::Move) {
                changed = runtime_.move_window(sender_pid, request.window,
                    request.bounds.x, request.bounds.y);
            } else {
                const Window* current = runtime_.manager().get(request.window);
                if (current != nullptr && current->owner_pid == sender_pid &&
                    (current->flags & Resizable) != 0U &&
                    (current->flags & Maximized) == 0U &&
                    request.bounds.width >= current->min_width &&
                    request.bounds.height >= current->min_height &&
                    request.bounds.width <= runtime_.manager().display_width() &&
                    request.bounds.height <= runtime_.manager().display_height() &&
                    backend_.resize_surface(backend_.context, sender_pid,
                        current->surface_id, request.bounds.width,
                        request.bounds.height)) {
                    changed = runtime_.resize_window(sender_pid, request.window,
                        request.bounds.width, request.bounds.height);
                }
            }
            if (changed) (void)persist_checkpoint(*client, sender_pid);
            return send_status(*client, control, changed ? 0 : -1);
        }
        if (operation == static_cast<uint16_t>(DispatcherOperation::SetTitle)) {
            if (packet_bytes != sizeof(TitleRequest)) {
                (void)send_status(*client, control, -1);
                return false;
            }
            TitleRequest request{};
            copy_bytes(&request, packet, static_cast<uint32_t>(sizeof(request)));
            if (!valid_title_request(request) ||
                !owns_window(sender_pid, request.window)) {
                (void)send_status(*client, control, -1);
                return false;
            }
            const bool changed = runtime_.set_title(sender_pid, request.window, request.title);
            if (changed) (void)persist_checkpoint(*client, sender_pid);
            return send_status(*client, control, changed ? 0 : -1);
        }
        if (operation == static_cast<uint16_t>(DispatcherOperation::SetVisible) ||
            operation == static_cast<uint16_t>(DispatcherOperation::CloseReply)) {
            if (packet_bytes != sizeof(StateRequest)) {
                (void)send_status(*client, control, -1);
                return false;
            }
            StateRequest request{};
            copy_bytes(&request, packet, static_cast<uint32_t>(sizeof(request)));
            if (!valid_state_request(request, operation) ||
                !owns_window(sender_pid, request.window)) {
                (void)send_status(*client, control, -1);
                return false;
            }
            bool changed = false;
            if (operation == static_cast<uint16_t>(DispatcherOperation::SetVisible))
                changed = runtime_.set_visible(sender_pid, request.window, request.value != 0U);
            else if (request.value <= 1U)
                changed = request.value == 0U ||
                    runtime_.destroy_window(sender_pid, request.window);
            if (operation == static_cast<uint16_t>(DispatcherOperation::CloseReply) &&
                request.value == 1U && changed)
                (void)authority_.note_window_destroyed(manager_pid_, sender_pid,
                    session_id_, session_generation_);
            if (changed && operation == static_cast<uint16_t>(DispatcherOperation::SetVisible))
                (void)persist_checkpoint(*client, sender_pid);
            return send_status(*client, control, changed ? 0 : -1);
        }
        return false;
    }

    bool handle_input(uint32_t sender_pid,
                      const sosos::input::RoutedEvent& event) noexcept {
        if (!initialized_ || sender_pid != input_pid_ ||
            event.target_client != manager_pid_ ||
            !sosos::input::valid(event.event)) return false;
        (void)runtime_.retry_pending_removals();
        return runtime_.handle_routed_input(event);
    }

    bool process_exit(uint32_t sender_pid) noexcept {
        if (!initialized_ || sender_pid <= 1U) return false;
        DispatcherClient* client = find_client(sender_pid);
        if (client == nullptr) return false;
        const ClientRecord* record = authority_.client(sender_pid);
        if (record == nullptr) return false;
        if (client->exit_checkpoint_attempted == 0U) {
            // Capture the complete pre-exit window set once. If a surface
            // detach must be retried, recapturing after partial cleanup would
            // overwrite the durable multi-window snapshot with only survivors.
            client->exit_checkpoint_attempted = 1U;
            (void)persist_checkpoint(*client, sender_pid);
        }
        if (!runtime_.process_exit(sender_pid)) return false;
        if (!authority_.client_exited(manager_pid_, sender_pid,
                session_id_, session_generation_)) return false;
        *client = {};
        return true;
    }

    void reap_dead_clients() noexcept {
        if (!initialized_) return;
        (void)runtime_.retry_pending_removals();
        for (const DispatcherClient& client : clients_) {
            if (client.active == 0U || client.pid == manager_pid_) continue;
            const auto alive = sosos::user::process_alive(client.pid);
            if (alive.ok() && alive.value == 0)
                (void)process_exit(client.pid);
        }
    }

    const Runtime& runtime() const noexcept { return runtime_; }
    const Authority& authority() const noexcept { return authority_; }
    uint32_t recovery_save_count() const noexcept { return recovery_saves_; }
    uint32_t recovery_restore_count() const noexcept { return recovery_restores_; }

private:
    Authority authority_;
    Runtime runtime_;
    DispatcherBackend backend_;
    DispatcherClient clients_[kAuthorityMaxClients];
    uint32_t manager_pid_;
    uint32_t input_pid_;
    uint64_t session_id_;
    uint32_t session_generation_;
    uint32_t internal_surface_id_;
    Handle internal_window_;
    RecoveryStorage recovery_storage_;
    bool recovery_enabled_;
    uint32_t recovery_saves_;
    uint32_t recovery_restores_;
    bool initialized_;

    static void copy_bytes(void* destination, const void* source,
                           uint32_t bytes) noexcept {
        auto* out = static_cast<uint8_t*>(destination);
        const auto* in = static_cast<const uint8_t*>(source);
        for (uint32_t i = 0U; i < bytes; ++i) out[i] = in[i];
    }

    bool persist_checkpoint(DispatcherClient& client, uint32_t owner_pid) noexcept {
        if (!recovery_enabled_ || client.application_id == 0U) return false;
        RecoveryJournal journal;
        if (!recovery_storage_.select_application(recovery_storage_.context,
                client.application_id) ||
            !journal.capture(runtime_.manager(), owner_pid, client.application_id) ||
            !journal.save_to_storage(recovery_storage_)) return false;
        ++recovery_saves_;
        return true;
    }

    DispatcherClient* find_client(uint32_t pid) noexcept {
        for (DispatcherClient& client : clients_)
            if (client.active != 0U && client.pid == pid) return &client;
        return nullptr;
    }

    bool register_client(uint32_t sender_pid, const void* packet,
                         uint32_t packet_bytes, const ControlHeader& control) noexcept {
        if (packet_bytes != sizeof(ClientHello)) return false;
        ClientHello request{};
        copy_bytes(&request, packet, static_cast<uint32_t>(sizeof(request)));
        if (!valid_control_header(request.control,
                static_cast<uint16_t>(DispatcherOperation::RegisterClient)) ||
            request.control.message.payload_bytes !=
                sizeof(ClientHello) - sizeof(service::MessageHeader) ||
            request.application_id == 0U || request.reserved != 0U ||
            request.response_endpoint == 0U || request.event_endpoint == 0U ||
            request.response_endpoint == request.event_endpoint ||
            find_client(sender_pid) != nullptr) return false;
        DispatcherClient* slot = nullptr;
        for (DispatcherClient& client : clients_)
            if (client.active == 0U) { slot = &client; break; }
        if (slot == nullptr || !authority_.register_client(manager_pid_, sender_pid,
                control.session_id, control.session_generation)) return false;
        *slot = {sender_pid, request.application_id, request.response_endpoint,
            request.event_endpoint, 1U, 0U, {0U, 0U, 0U, 0U, 0U, 0U}};
        if (send_status(*slot, control, 0)) return true;
        (void)authority_.unregister_client(manager_pid_, sender_pid,
            session_id_, session_generation_);
        *slot = {};
        return false;
    }

    bool unregister_client(uint32_t sender_pid, uint32_t packet_bytes,
                           const ControlHeader& control) noexcept {
        if (packet_bytes != sizeof(ControlHeader)) return false;
        DispatcherClient* client = find_client(sender_pid);
        const ClientRecord* record = authority_.client(sender_pid);
        if (client == nullptr || record == nullptr || record->live_windows != 0U ||
            runtime_.has_windows(sender_pid)) return false;
        (void)persist_checkpoint(*client, sender_pid);
        if (!authority_.unregister_client(manager_pid_, sender_pid,
                control.session_id, control.session_generation)) return false;
        const bool sent = send_status(*client, control, 0);
        *client = {};
        return sent;
    }

    bool create_window(uint32_t owner_pid, const void* packet,
                       uint32_t packet_bytes, const ControlHeader& control,
                       DispatcherClient& client) noexcept {
        if (packet_bytes != sizeof(CreateWindowRequest)) return false;
        CreateWindowRequest request{};
        copy_bytes(&request, packet, static_cast<uint32_t>(sizeof(request)));
        if (!valid_control_header(request.control,
                static_cast<uint16_t>(DispatcherOperation::Create)) ||
            request.control.message.payload_bytes !=
                sizeof(CreateWindowRequest) - sizeof(service::MessageHeader) ||
            !valid_rect(request.bounds) || request.min_width < 80U ||
            request.min_height <= kTitleBarHeight ||
            request.min_width > request.bounds.width ||
            request.min_height > request.bounds.height ||
            (request.window_flags & ~kCreationFlags) != 0U ||
            (((request.window_flags & Resizable) != 0U) &&
             !backend_.supports_resize(backend_.context))) return false;
        const ClientRecord* record = authority_.client(owner_pid);
        if (record == nullptr || record->live_windows >= kAuthorityMaxWindowsPerClient)
            return false;
        RecoveryJournal recovery;
        const WindowCheckpoint* checkpoint = nullptr;
        if (recovery_enabled_ && client.application_id != 0U &&
            recovery_storage_.select_application(recovery_storage_.context,
                client.application_id) &&
            recovery.load_from_storage(recovery_storage_) &&
            recovery.application_id() == client.application_id &&
            recovery.count() != 0U) {
            checkpoint = recovery.at(0U);
            if (checkpoint != nullptr &&
                checkpoint->restore_bounds.width == request.bounds.width &&
                checkpoint->restore_bounds.height == request.bounds.height) {
                request.bounds.x = checkpoint->restore_bounds.x;
                request.bounds.y = checkpoint->restore_bounds.y;
                request.min_width = checkpoint->min_width;
                request.min_height = checkpoint->min_height;
                request.window_flags = checkpoint->creation_flags;
            } else checkpoint = nullptr;
        }
        SurfaceLease surface{};
        if (!backend_.create_surface(backend_.context, owner_pid,
                request.bounds, &surface)) return false;
        if (surface.surface_id == 0U || surface.shared_handle == 0U ||
            surface.client_mapping_base == 0U) {
            // A backend may fail after reserving a compositor slot. If it
            // supplied a usable surface identifier, release that reservation
            // instead of leaking it on an invalid lease response.
            if (surface.surface_id != 0U)
                (void)backend_.remove_surface(backend_.context, owner_pid,
                    surface.surface_id);
            return false;
        }
        Handle window{};
        const char* restored_title = checkpoint != nullptr
            ? checkpoint->title : "Application";
        if (!runtime_.create_window(owner_pid, surface.surface_id, request.bounds,
                request.min_width, request.min_height, request.window_flags,
                restored_title, &window)) return false;
        if (!authority_.note_window_created(manager_pid_, owner_pid,
                control.session_id, control.session_generation)) {
            (void)runtime_.destroy_window(owner_pid, window);
            return false;
        }
        // Preserve desktop-shell keyboard focus while applications open.
        // Clicking an application window still promotes it through the WM.
        if (internal_window_.generation != 0U)
            (void)runtime_.focus(internal_window_);
        if (checkpoint != nullptr) {
            bool restored = true;
            if ((checkpoint->state_flags & Minimized) != 0U)
                restored = runtime_.minimize(owner_pid, window);
            else if ((checkpoint->state_flags & Maximized) != 0U)
                restored = runtime_.maximize(owner_pid, window);
            if (restored && (checkpoint->state_flags & Visible) == 0U)
                restored = runtime_.set_visible(owner_pid, window, false);
            if (!restored) {
                if (runtime_.destroy_window(owner_pid, window))
                    (void)authority_.note_window_destroyed(manager_pid_, owner_pid,
                        session_id_, session_generation_);
                (void)persist_checkpoint(client, owner_pid);
                return false;
            }
        }
        if (checkpoint != nullptr) ++recovery_restores_;
        (void)persist_checkpoint(client, owner_pid);
        ControlReply reply{};
        reply.control = control;
        reply.control.message.payload_bytes =
            static_cast<uint32_t>(sizeof(reply) - sizeof(service::MessageHeader));
        reply.window = window;
        reply.surface_id = surface.surface_id;
        reply.shared_handle = surface.shared_handle;
        reply.client_mapping_base = surface.client_mapping_base;
        if (backend_.send_reply(backend_.context, client.response_endpoint, reply))
            return true;
        if (runtime_.destroy_window(owner_pid, window))
            (void)authority_.note_window_destroyed(manager_pid_, owner_pid,
                session_id_, session_generation_);
        (void)persist_checkpoint(client, owner_pid);
        return false;
    }

    bool dispatch_window_operation(uint32_t owner_pid, Handle window,
            ControlOperation operation, DispatcherClient& client,
            const ControlHeader& control) noexcept {
        bool changed = false;
        if (operation == ControlOperation::Destroy) {
            changed = runtime_.destroy_window(owner_pid, window);
            if (changed) (void)authority_.note_window_destroyed(manager_pid_,
                owner_pid, session_id_, session_generation_);
        } else if (operation == ControlOperation::Focus) {
            changed = runtime_.focus(window);
        } else if (operation == ControlOperation::Minimize) {
            changed = runtime_.minimize(owner_pid, window);
        } else if (operation == ControlOperation::Maximize) {
            changed = runtime_.maximize(owner_pid, window);
        } else if (operation == ControlOperation::Restore) {
            changed = runtime_.restore(owner_pid, window);
        } else if (operation == ControlOperation::Damage) {
            const Window* current = runtime_.manager().get(window);
            changed = current != nullptr && backend_.damage_surface(
                backend_.context, owner_pid, current->surface_id);
        }
        return send_status(client, control, changed ? 0 : -1);
    }

    bool owns_window(uint32_t owner_pid, Handle handle) const noexcept {
        const Window* window = runtime_.manager().get(handle);
        return window != nullptr && window->owner_pid == owner_pid;
    }

    bool send_status(DispatcherClient& client, const ControlHeader& control,
                     int32_t status) noexcept {
        ControlReply reply{};
        reply.control = control;
        reply.control.message.payload_bytes =
            static_cast<uint32_t>(sizeof(reply) - sizeof(service::MessageHeader));
        reply.control.message.status = status;
        return backend_.send_reply(backend_.context, client.response_endpoint, reply);
    }

    static bool apply_window_adapter(void* context, const Window& window,
                                     bool focused) noexcept {
        auto& self = *static_cast<Dispatcher*>(context);
        return self.backend_.apply_window(self.backend_.context, window, focused);
    }

    static bool remove_window_adapter(void* context, uint32_t owner_pid,
                                      uint32_t surface_id) noexcept {
        auto& self = *static_cast<Dispatcher*>(context);
        return self.backend_.remove_surface(self.backend_.context,
            owner_pid, surface_id);
    }

    static bool deliver_input_adapter(void* context, uint32_t owner_pid,
                                      const WindowInputEvent& input) noexcept {
        auto& self = *static_cast<Dispatcher*>(context);
        DispatcherClient* client = self.find_client(owner_pid);
        if (client == nullptr) return false;
        const ClientEvent event{input.window, input.pointer_x, input.pointer_y,
            ClientEventKind::Input, 0U, input.event};
        return self.backend_.send_event(self.backend_.context, owner_pid,
            client->event_endpoint, event);
    }

    static bool request_close_adapter(void* context, uint32_t owner_pid,
                                      Handle window) noexcept {
        auto& self = *static_cast<Dispatcher*>(context);
        DispatcherClient* client = self.find_client(owner_pid);
        if (client == nullptr) return false;
        const ClientEvent event{window, 0, 0,
            ClientEventKind::CloseRequest, 0U, {}};
        return self.backend_.send_event(self.backend_.context, owner_pid,
            client->event_endpoint, event);
    }

    bool valid_state_request(const StateRequest& request,
                             uint16_t operation) const noexcept {
        return valid_control_header(request.control, operation) &&
            request.control.message.payload_bytes ==
                sizeof(StateRequest) - sizeof(service::MessageHeader) &&
            valid_handle(request.window) && request.value <= 1U;
    }
};

} // namespace sosos::wm

#endif

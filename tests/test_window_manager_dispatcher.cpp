#include "sosos/window_manager_dispatcher.hpp"

namespace {
struct RecoveryMemory {
    uint8_t image[sosos::wm::RecoveryJournal::kImageCapacity];
    uint32_t length;
    uint32_t application_id;
};
bool select_recovery(void* raw,uint32_t application_id) noexcept {
    auto& memory=*static_cast<RecoveryMemory*>(raw);
    memory.application_id=application_id;return application_id!=0U;
}
bool read_recovery(void* raw,uint8_t* output,uint32_t capacity,uint32_t* length) noexcept {
    auto& memory=*static_cast<RecoveryMemory*>(raw);
    if(output==nullptr||length==nullptr||memory.length==0U||memory.length>capacity)return false;
    for(uint32_t i=0U;i<memory.length;++i)output[i]=memory.image[i];
    *length=memory.length;return true;
}
bool write_recovery(void* raw,const uint8_t* input,uint32_t length) noexcept {
    auto& memory=*static_cast<RecoveryMemory*>(raw);
    if(input==nullptr||length>sizeof(memory.image))return false;
    for(uint32_t i=0U;i<length;++i)memory.image[i]=input[i];
    memory.length=length;return true;
}
struct State {
    uint32_t next_surface;
    uint32_t created;
    uint32_t removed;
    uint32_t applied;
    uint32_t damaged;
    uint32_t resized;
    uint32_t events;
    uint32_t replies;
    uint32_t last_owner;
    bool fail_next_surface;
    bool invalid_next_surface;
    uint64_t last_event_endpoint;
    sosos::wm::ControlReply last_reply;
    sosos::wm::ClientEvent last_event;
};

bool create_surface(void* raw, uint32_t owner, const sosos::wm::Rect&,
                    sosos::wm::SurfaceLease* lease) noexcept {
    auto& state = *static_cast<State*>(raw);
    if (lease == nullptr || owner <= 1U) return false;
    if (state.fail_next_surface) {
        state.fail_next_surface = false;
        return false;
    }
    const uint32_t id = ++state.next_surface;
    if (state.invalid_next_surface) {
        state.invalid_next_surface = false;
        *lease = {id, 0U, 0U, 0x70000000ULL + static_cast<uint64_t>(id) * 0x10000ULL};
    } else {
        *lease = {id, 0U, 0x1000U + id, 0x70000000ULL + static_cast<uint64_t>(id) * 0x10000ULL};
    }
    ++state.created;
    state.last_owner = owner;
    return true;
}
bool remove_surface(void* raw, uint32_t owner, uint32_t) noexcept {
    auto& state = *static_cast<State*>(raw);
    ++state.removed;
    state.last_owner = owner;
    return true;
}
bool apply_window(void* raw, const sosos::wm::Window&, bool) noexcept {
    ++static_cast<State*>(raw)->applied;
    return true;
}
bool damage_surface(void* raw, uint32_t, uint32_t) noexcept {
    ++static_cast<State*>(raw)->damaged;
    return true;
}
bool resize_surface(void* raw, uint32_t, uint32_t, uint32_t, uint32_t) noexcept {
    ++static_cast<State*>(raw)->resized;
    return true;
}
bool supports_resize(void*) noexcept { return true;}
bool send_event(void* raw, uint32_t owner, uint64_t endpoint,
                const sosos::wm::ClientEvent& event) noexcept {
    auto& state = *static_cast<State*>(raw);
    ++state.events;
    state.last_owner = owner;
    state.last_event_endpoint = endpoint;
    state.last_event = event;
    return true;
}
bool send_reply(void* raw, uint64_t endpoint,
                const sosos::wm::ControlReply& reply) noexcept {
    auto& state = *static_cast<State*>(raw);
    if (endpoint == 0U) return false;
    ++state.replies;
    state.last_reply = reply;
    return true;
}

template <typename T>
void initialize_control(T& request, uint16_t operation, uint32_t id) {
    request.control.message = {sosos::service::kProtocolVersion,
        sosos::wm::kWindowManagerServiceId, operation, id,
        static_cast<uint32_t>(sizeof(T) - sizeof(sosos::service::MessageHeader)), 0};
    request.control.session_id = 900U;
    request.control.session_generation = 7U;
}
}

int main() {
    using namespace sosos;
    using namespace sosos::wm;
    State state{};
    RecoveryMemory recovery_memory{};
    Dispatcher dispatcher;
    const RecoveryStorage recovery_storage{&recovery_memory,read_recovery,write_recovery,select_recovery};
    if (!dispatcher.configure_recovery(recovery_storage)) return 26;
    const DispatcherBackend backend{&state, create_surface, remove_surface,
        apply_window, damage_surface, resize_surface, supports_resize, send_event, send_reply};
    if (!dispatcher.initialize(10U, 900U, 7U, 11U, 800U, 600U, backend)) return 1;
    if (!dispatcher.set_internal_surface_id(10U, 99U)) return 19;
    Handle shell_window{};
    if (!dispatcher.create_internal_window(10U, {140, 110, 520U, 320U},
            80U, 80U, Movable | Closable, "Desktop Shell", &shell_window) ||
        dispatcher.register_internal_client(10U, 0xA0U, 0xA0U) ||
        !dispatcher.register_internal_client(10U, 0xA0U, 0xA1U)) return 20;

    ClientHello hello{};
    initialize_control(hello, static_cast<uint16_t>(DispatcherOperation::RegisterClient), 1U);
    hello.application_id = 77U;
    hello.response_endpoint = 0xA1U;
    hello.event_endpoint = 0xA2U;
    ClientHello aliased_endpoints = hello;
    aliased_endpoints.response_endpoint = 0xA3U;
    aliased_endpoints.event_endpoint = 0xA3U;
    if (dispatcher.handle_request(20U, &aliased_endpoints,
                                  sizeof(aliased_endpoints))) return 66;
    if (!dispatcher.handle_request(20U, &hello, sizeof(hello))) return 2;
    if (dispatcher.authority().client(20U) == nullptr || state.replies != 1U) return 3;

    CreateWindowRequest create{};
    initialize_control(create, static_cast<uint16_t>(DispatcherOperation::Create), 2U);
    create.bounds = {40, 50, 320U, 220U};
    create.min_width = 120U;
    create.min_height = 80U;
    create.window_flags = kCreationFlags;
    if (!dispatcher.handle_request(20U, &create, sizeof(create))) return 4;
    const ControlReply created = state.last_reply;
    if (created.control.message.status != 0 || created.window.generation == 0U ||
        created.surface_id == 0U || created.shared_handle == 0U ||
        created.client_mapping_base == 0U || state.created != 1U ||
        dispatcher.authority().client(20U)->live_windows != 1U) return 5;
    const Handle after_app_open = dispatcher.runtime().manager().focused();
    if (after_app_open.slot != shell_window.slot ||
        after_app_open.generation != shell_window.generation) return 21;

    WindowRequest focus{};
    initialize_control(focus, static_cast<uint16_t>(DispatcherOperation::Focus), 32U);
    focus.window = created.window;
    if (!dispatcher.handle_request(20U, &focus, sizeof(focus))) return 22;
    const Handle after_click = dispatcher.runtime().manager().focused();
    if (after_click.slot != created.window.slot ||
        after_click.generation != created.window.generation) return 23;
    // A registered client must receive a terminal denial for a malformed or
    // foreign handle instead of waiting forever on its response endpoint.
    WindowRequest invalid_focus{};
    initialize_control(invalid_focus,
        static_cast<uint16_t>(DispatcherOperation::Focus), 33U);
    invalid_focus.window = {created.window.slot, 0U, created.window.generation + 1U};
    const uint32_t replies_before_invalid = state.replies;
    if (dispatcher.handle_request(20U, &invalid_focus, sizeof(invalid_focus)) ||
        state.replies != replies_before_invalid + 1U ||
        state.last_reply.control.message.request_id != 33U ||
        state.last_reply.control.message.status == 0) return 67;

    GeometryRequest move{};
    initialize_control(move, static_cast<uint16_t>(DispatcherOperation::Move), 3U);
    move.window = created.window;
    move.bounds = {90, 100, 320U, 220U};
    if (!dispatcher.handle_request(20U, &move, sizeof(move))) return 6;
    const Window* moved = dispatcher.runtime().manager().get(created.window);
    if (moved == nullptr || moved->bounds.x != 90 || moved->bounds.y != 100) return 7;

    GeometryRequest resize{};
    initialize_control(resize, static_cast<uint16_t>(DispatcherOperation::Resize), 30U);
    resize.window = created.window;
    resize.bounds = {90, 100, 360U, 240U};
    if (!dispatcher.handle_request(20U, &resize, sizeof(resize)) ||
        state.resized != 1U) return 17;
    moved = dispatcher.runtime().manager().get(created.window);
    if (moved == nullptr || moved->bounds.width != 360U ||
        moved->bounds.height != 240U) return 18;

    WindowRequest damage{};
    initialize_control(damage, static_cast<uint16_t>(DispatcherOperation::Damage), 31U);
    damage.window = created.window;
    if (!dispatcher.handle_request(20U, &damage, sizeof(damage)) ||
        state.damaged != 1U) return 16;

    WindowRequest spoof{};
    initialize_control(spoof, static_cast<uint16_t>(DispatcherOperation::Focus), 4U);
    spoof.window = created.window;
    if (dispatcher.handle_request(21U, &spoof, sizeof(spoof))) return 8;

    const input::InputEvent key{input::kEventVersion, input::EventType::Key,
        static_cast<uint8_t>('K'), 0U, 0U, 0, 0};
    const input::RoutedEvent routed{10U, 100, 160, key};
    if (dispatcher.handle_input(99U, routed)) return 9;
    if (!dispatcher.handle_input(11U, routed)) return 10;
    if (state.events != 1U || state.last_owner != 20U ||
        state.last_event_endpoint != 0xA2U ||
        state.last_event.kind != ClientEventKind::Input ||
        state.last_event.input.ascii != static_cast<uint8_t>('K')) return 11;

    // The Input Service reports absolute pointer coordinates. The WM may
    // start after earlier mouse movement, so it must not replay the delta
    // against its own zero-initialized pointer position.
    const input::InputEvent mouse_down{input::kEventVersion,
        input::EventType::Mouse, 0U, 1U, 0U, -40, 330};
    const input::RoutedEvent routed_mouse{10U, 100, 160, mouse_down};
    if (!dispatcher.handle_input(11U, routed_mouse) ||
        dispatcher.runtime().pointer_x() != 100 ||
        dispatcher.runtime().pointer_y() != 160 ||
        dispatcher.runtime().manager().focused().slot != created.window.slot ||
        state.events != 2U || state.last_event.pointer_x != 100 ||
        state.last_event.pointer_y != 160) return 24;
    const input::InputEvent mouse_up{input::kEventVersion,
        input::EventType::Mouse, 0U, 0U, 0U, 0, 0};
    const input::RoutedEvent routed_release{10U, 100, 160, mouse_up};
    if (!dispatcher.handle_input(11U, routed_release) ||
        state.events != 3U) return 25;

    WindowRequest destroy{};
    initialize_control(destroy, static_cast<uint16_t>(DispatcherOperation::Destroy), 5U);
    destroy.window = created.window;
    if (!dispatcher.handle_request(20U, &destroy, sizeof(destroy))) return 12;
    if (dispatcher.authority().client(20U)->live_windows != 0U ||
        dispatcher.runtime().manager().get(created.window) != nullptr ||
        state.removed != 1U) return 13;

    // Surface allocation rejection must return a terminal negative reply.
    state.fail_next_surface = true;
    CreateWindowRequest rejected_create{};
    initialize_control(rejected_create,
        static_cast<uint16_t>(DispatcherOperation::Create), 50U);
    rejected_create.bounds = {40, 50, 320U, 220U};
    rejected_create.min_width = 120U;
    rejected_create.min_height = 80U;
    rejected_create.window_flags = Movable | Closable;
    if (dispatcher.handle_request(20U, &rejected_create,
            sizeof(rejected_create))) return 41;
    if (state.last_reply.control.message.request_id != 50U ||
        state.last_reply.control.message.status == 0 ||
        state.last_reply.control.message.operation !=
            static_cast<uint16_t>(DispatcherOperation::Create)) return 42;
    const uint32_t removed_before_invalid_lease = state.removed;
    state.invalid_next_surface = true;
    rejected_create.control.message.request_id = 51U;
    if (dispatcher.handle_request(20U, &rejected_create,
            sizeof(rejected_create)) ||
        state.removed != removed_before_invalid_lease + 1U ||
        state.last_reply.control.message.request_id != 51U ||
        state.last_reply.control.message.status == 0) return 77;

    ControlHeader bye{};
    bye.message = {service::kProtocolVersion, kWindowManagerServiceId,
        static_cast<uint16_t>(DispatcherOperation::UnregisterClient), 6U,
        static_cast<uint32_t>(sizeof(ControlHeader) - sizeof(service::MessageHeader)), 0};
    bye.session_id = 900U;
    bye.session_generation = 7U;
    if (!dispatcher.handle_request(20U, &bye, sizeof(bye))) return 14;
    if (dispatcher.authority().client(20U) != nullptr) return 15;

    ClientHello crash_hello{};
    initialize_control(crash_hello, static_cast<uint16_t>(DispatcherOperation::RegisterClient), 7U);
    crash_hello.application_id = 77U;
    crash_hello.response_endpoint = 0xB1U;
    crash_hello.event_endpoint = 0xB2U;
    if (!dispatcher.handle_request(20U, &crash_hello, sizeof(crash_hello))) return 27;
    CreateWindowRequest crash_create{};
    initialize_control(crash_create, static_cast<uint16_t>(DispatcherOperation::Create), 8U);
    crash_create.bounds = {40, 50, 320U, 220U};
    crash_create.min_width = 120U;
    crash_create.min_height = 80U;
    crash_create.window_flags = Movable | Closable;
    if (!dispatcher.handle_request(20U, &crash_create, sizeof(crash_create))) return 28;
    const Handle crash_window = state.last_reply.window;
    GeometryRequest crash_move{};
    initialize_control(crash_move, static_cast<uint16_t>(DispatcherOperation::Move), 9U);
    crash_move.window = crash_window;
    crash_move.bounds = {175, 205, 320U, 220U};
    if (!dispatcher.handle_request(20U, &crash_move, sizeof(crash_move))) return 29;
    if (!dispatcher.process_exit(20U) || recovery_memory.length == 0U ||
        dispatcher.recovery_save_count() == 0U) return 30;

    ClientHello restarted_hello{};
    initialize_control(restarted_hello, static_cast<uint16_t>(DispatcherOperation::RegisterClient), 10U);
    restarted_hello.application_id = 77U;
    restarted_hello.response_endpoint = 0xC1U;
    restarted_hello.event_endpoint = 0xC2U;
    if (!dispatcher.handle_request(21U, &restarted_hello, sizeof(restarted_hello))) return 31;
    CreateWindowRequest restarted_create{};
    initialize_control(restarted_create, static_cast<uint16_t>(DispatcherOperation::Create), 11U);
    restarted_create.bounds = {40, 50, 320U, 220U};
    restarted_create.min_width = 120U;
    restarted_create.min_height = 80U;
    restarted_create.window_flags = Movable | Closable;
    if (!dispatcher.handle_request(21U, &restarted_create, sizeof(restarted_create))) return 32;
    const Window* restored = dispatcher.runtime().manager().get(state.last_reply.window);
    if (restored == nullptr || restored->bounds.x != 175 || restored->bounds.y != 205 ||
        dispatcher.recovery_restore_count() != 1U) return 33;

    GeometryRequest persisted_move{};
    initialize_control(persisted_move, static_cast<uint16_t>(DispatcherOperation::Move), 12U);
    persisted_move.window = state.last_reply.window;
    persisted_move.bounds = {250, 260, 320U, 220U};
    if (!dispatcher.handle_request(21U, &persisted_move, sizeof(persisted_move)))
        return 34;
    TitleRequest persisted_title{};
    initialize_control(persisted_title,
        static_cast<uint16_t>(DispatcherOperation::SetTitle), 15U);
    persisted_title.window = persisted_move.window;
    constexpr char recovered_title[] = "Recovered Editor";
    for (uint32_t i = 0U; i < sizeof(recovered_title); ++i)
        persisted_title.title[i] = recovered_title[i];
    if (!dispatcher.handle_request(21U, &persisted_title, sizeof(persisted_title)) ||
        state.last_reply.control.message.status != 0) return 68;
    WindowRequest minimize{};
    initialize_control(minimize,
        static_cast<uint16_t>(DispatcherOperation::Minimize), 16U);
    minimize.window = persisted_move.window;
    if (!dispatcher.handle_request(21U, &minimize, sizeof(minimize)) ||
        state.last_reply.control.message.status != 0) return 69;
    StateRequest hide_minimized{};
    initialize_control(hide_minimized,
        static_cast<uint16_t>(DispatcherOperation::SetVisible), 17U);
    hide_minimized.window = persisted_move.window;
    hide_minimized.value = 0U;
    if (!dispatcher.handle_request(21U, &hide_minimized, sizeof(hide_minimized)) ||
        state.last_reply.control.message.status != 0) return 70;

    // Simulate a full OS reboot: a fresh dispatcher has no process-exit callback
    // to help it, so it must reconstruct the moved placement from disk storage.
    State reboot_state{};
    Dispatcher rebooted;
    if (!rebooted.configure_recovery(recovery_storage)) return 35;
    const DispatcherBackend reboot_backend{&reboot_state, create_surface, remove_surface,
        apply_window, damage_surface, resize_surface, supports_resize, send_event, send_reply};
    if (!rebooted.initialize(30U, 900U, 7U, 31U, 800U, 600U, reboot_backend) ||
        !rebooted.set_internal_surface_id(30U, 199U)) return 36;
    Handle reboot_shell{};
    if (!rebooted.create_internal_window(30U, {140, 110, 520U, 320U},
            80U, 80U, Movable | Closable, "Desktop Shell", &reboot_shell) ||
        !rebooted.register_internal_client(30U, 0xD0U, 0xD3U)) return 37;
    ClientHello reboot_hello{};
    initialize_control(reboot_hello, static_cast<uint16_t>(DispatcherOperation::RegisterClient), 13U);
    reboot_hello.application_id = 77U;
    reboot_hello.response_endpoint = 0xD1U;
    reboot_hello.event_endpoint = 0xD2U;
    if (!rebooted.handle_request(22U, &reboot_hello, sizeof(reboot_hello))) return 38;
    CreateWindowRequest reboot_create{};
    initialize_control(reboot_create, static_cast<uint16_t>(DispatcherOperation::Create), 14U);
    reboot_create.bounds = {40, 50, 320U, 220U};
    reboot_create.min_width = 120U;
    reboot_create.min_height = 80U;
    reboot_create.window_flags = Movable | Closable;
    if (!rebooted.handle_request(22U, &reboot_create, sizeof(reboot_create))) return 39;
    const Window* reboot_restored = rebooted.runtime().manager().get(reboot_state.last_reply.window);
    if (reboot_restored == nullptr) return 40;
    if (reboot_restored->bounds.x != 250 || reboot_restored->bounds.y != 260)
        return 71;
    if (reboot_restored->title[0] != 'R') return 72;
    if (reboot_restored->title[13] != 't') return 73;
    if ((reboot_restored->flags & Minimized) == 0U) return 74;
    if ((reboot_restored->flags & Visible) != 0U) return 75;
    if (rebooted.recovery_restore_count() != 1U) return 76;
    return 0;
}

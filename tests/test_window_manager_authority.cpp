#include "sosos/window_manager_authority.hpp"

int main() {
    using namespace sosos;
    using namespace sosos::wm;
    Authority authority;
    if (!authority.bind(42U, 9001U, 3U)) return 1;
    if (authority.bind(42U, 9001U, 3U)) return 2;
    if (authority.bind(43U, 9002U, 4U)) return 3;
    if (!authority.authorize_manager(42U, 9001U, 3U)) return 4;
    if (authority.authorize_manager(7U, 9001U, 3U)) return 5;
    if (authority.authorize_manager(42U, 9002U, 3U)) return 6;
    if (authority.authorize_manager(42U, 9001U, 4U)) return 7;
    if (!authority.register_client(42U, 100U, 9001U, 3U)) return 8;
    if (authority.register_client(7U, 101U, 9001U, 3U)) return 9;
    if (authority.register_client(42U, 100U, 9001U, 3U)) return 10;
    if (authority.register_client(42U, 42U, 9001U, 3U)) return 11;
    if (!authority.authorize_client(100U, 100U, 9001U, 3U)) return 12;
    if (authority.authorize_client(101U, 100U, 9001U, 3U)) return 13;
    if (authority.authorize_client(100U, 101U, 9001U, 3U)) return 14;
    if (authority.note_window_created(100U, 100U, 9001U, 3U)) return 15;
    for (uint32_t i = 0U; i < kAuthorityMaxWindowsPerClient; ++i)
        if (!authority.note_window_created(42U, 100U, 9001U, 3U)) return 16;
    if (authority.note_window_created(42U, 100U, 9001U, 3U)) return 17;
    if (authority.client(100U)->live_windows != kAuthorityMaxWindowsPerClient) return 18;
    if (!authority.note_window_destroyed(42U, 100U, 9001U, 3U)) return 19;
    if (authority.unregister_client(42U, 100U, 9001U, 3U)) return 36;
    for (uint32_t i = 1U; i < kAuthorityMaxWindowsPerClient; ++i)
        if (!authority.note_window_destroyed(42U, 100U, 9001U, 3U)) return 37;
    if (!authority.unregister_client(42U, 100U, 9001U, 3U)) return 20;
    if (authority.client(100U) != nullptr) return 21;
    if (!authority.register_client(42U, 101U, 9001U, 3U)) return 22;
    if (authority.client_exited(7U, 101U, 9001U, 3U)) return 38;
    if (!authority.client_exited(42U, 101U, 9001U, 3U) ||
        authority.client(101U) != nullptr) return 23;

    CreateRequest create{};
    create.control.message = {sosos::service::kProtocolVersion, kWindowManagerServiceId,
        static_cast<uint16_t>(ControlOperation::Create), 1U,
        static_cast<uint32_t>(sizeof(CreateRequest) - sizeof(sosos::service::MessageHeader)), 0};
    create.control.session_id = 9001U;
    create.control.session_generation = 3U;
    create.surface_id = 55U;
    create.bounds = {10, 10, 320U, 220U};
    create.min_width = 100U;
    create.min_height = 80U;
    create.window_flags = kCreationFlags;
    if (!valid_create_request(create)) return 24;
    auto malformed = create;
    malformed.control.message.service = static_cast<uint16_t>(sosos::service::Service::Display);
    if (valid_create_request(malformed)) return 33;
    malformed = create;
    malformed.control.message.payload_bytes = 0xFFFFFFFFU;
    if (valid_create_request(malformed)) return 34;
    malformed = create;
    malformed.control.message.request_id = 0U;
    if (valid_create_request(malformed)) return 35;
    static_assert(sizeof(CreateRequest) <= 64U);
    static_assert(sizeof(WindowRequest) <= 64U);
    static_assert(sizeof(GeometryRequest) <= 64U);
    static_assert(sizeof(TitleRequest) <= 64U);
    create.surface_id = 0U;
    if (valid_create_request(create)) return 25;

    WindowRequest destroy{};
    destroy.control = create.control;
    destroy.control.message.operation = static_cast<uint16_t>(ControlOperation::Destroy);
    destroy.control.message.payload_bytes = static_cast<uint32_t>(sizeof(WindowRequest) - sizeof(sosos::service::MessageHeader));
    destroy.window = {0U, 0U, 1U};
    if (!valid_window_request(destroy, ControlOperation::Destroy)) return 26;
    destroy.window.reserved = 1U;
    if (valid_window_request(destroy, ControlOperation::Destroy)) return 27;

    GeometryRequest move{};
    move.control = destroy.control;
    move.control.message.operation = static_cast<uint16_t>(ControlOperation::Move);
    move.control.message.payload_bytes = static_cast<uint32_t>(sizeof(GeometryRequest) - sizeof(sosos::service::MessageHeader));
    move.window = {1U, 0U, 2U};
    move.bounds = {4, 5, 200U, 120U};
    if (!valid_geometry_request(move, ControlOperation::Move)) return 28;
    move.bounds.x = -1;
    if (valid_geometry_request(move, ControlOperation::Move)) return 29;

    TitleRequest title{};
    title.control = destroy.control;
    title.control.message.operation = static_cast<uint16_t>(ControlOperation::SetTitle);
    title.control.message.payload_bytes = static_cast<uint32_t>(sizeof(TitleRequest) - sizeof(sosos::service::MessageHeader));
    title.window = {1U, 0U, 2U};
    title.title[0] = 'O';
    title.title[1] = 'K';
    if (!valid_title_request(title)) return 30;
    for (uint32_t i = 0U; i < sizeof(title.title); ++i) title.title[i] = 'X';
    if (valid_title_request(title)) return 31;

    authority.revoke();
    if (authority.manager_pid() != 0U ||
        authority.authorize_manager(42U, 9001U, 3U) ||
        authority.client(101U) != nullptr) return 32;
    return 0;
}

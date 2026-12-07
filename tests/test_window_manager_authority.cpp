#include "sosos/window_manager_authority.hpp"

int main() {
    using namespace sosos::wm;
    Authority authority;
    if (authority.bind(42U, 9001U, 3U)) return 1;
    if (!authority.bind(42U, 9001U, 3U)) return 2;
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
    if (!authority.unregister_client(42U, 100U, 9001U, 3U)) return 20;
    if (authority.client(100U) != nullptr) return 21;
    if (!authority.register_client(42U, 101U, 9001U, 3U)) return 22;
    if (!authority.client_exited(101U) || authority.client(101U) != nullptr) return 23;

    ControlRequest request{};
    request.version = 1U;
    request.operation = static_cast<uint16_t>(ControlOperation::Create);
    request.session_id = 9001U;
    request.session_generation = 3U;
    request.client_pid = 100U;
    request.surface_id = 55U;
    request.bounds = {10, 10, 320U, 220U};
    request.min_width = 100U;
    request.min_height = 80U;
    request.window_flags = kCreationFlags;
    if (!valid_control_request(request)) return 24;
    request.surface_id = 0U;
    if (valid_control_request(request)) return 25;
    request.surface_id = 55U;
    request.session_generation = 0U;
    if (valid_control_request(request)) return 26;
    request.session_generation = 3U;
    request.operation = 0xFFFFU;
    if (valid_control_request(request)) return 27;
    request.operation = static_cast<uint16_t>(ControlOperation::Destroy);
    request.window = {0U, 0U, 1U};
    if (!valid_control_request(request)) return 28;
    request.window.reserved = 1U;
    if (valid_control_request(request)) return 29;

    authority.revoke();
    if (authority.manager_pid() != 0U ||
        authority.authorize_manager(42U, 9001U, 3U) ||
        authority.client(101U) != nullptr) return 30;
    return 0;
}

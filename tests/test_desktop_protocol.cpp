#include "sosos/desktop_protocol.hpp"
int main() {
    using namespace sosos;
    desktop::WindowManagerBind bind{};
    bind.header = {service::kProtocolVersion,
                   static_cast<uint16_t>(service::Service::Display),
                   static_cast<uint16_t>(desktop::AuthorityOperation::Bind),
                   1U,
                   static_cast<uint32_t>(sizeof(desktop::WindowManagerBind) -
                                         sizeof(service::MessageHeader)),
                   0};
    bind.manager_pid = 42U;
    bind.session_generation = 1U;
    bind.session_id = 0x2A004D3232ULL;
    bind.init_pid = 7U;
    if (!desktop::valid_window_manager_bind(bind,
            static_cast<uint16_t>(service::Service::Display), 7U, 7U)) return 1;
    if (desktop::valid_window_manager_bind(bind,
            static_cast<uint16_t>(service::Service::Display), 7U, 8U)) return 7;
    auto invalid = bind;
    invalid.manager_pid = 1U;
    if (desktop::valid_window_manager_bind(invalid,
            static_cast<uint16_t>(service::Service::Display), 7U, 7U)) return 2;
    invalid = bind;
    invalid.header.service = static_cast<uint16_t>(service::Service::Input);
    if (desktop::valid_window_manager_bind(invalid,
            static_cast<uint16_t>(service::Service::Display), 7U, 7U)) return 3;
    invalid = bind;
    invalid.init_pid = 8U;
    if (desktop::valid_window_manager_bind(invalid,
            static_cast<uint16_t>(service::Service::Display), 7U, 7U)) return 4;
    invalid = bind;
    invalid.session_generation = 0U;
    if (desktop::valid_window_manager_bind(invalid,
            static_cast<uint16_t>(service::Service::Display), 7U, 7U)) return 5;
    invalid = bind;
    invalid.reserved = 1U;
    if (desktop::valid_window_manager_bind(invalid,
            static_cast<uint16_t>(service::Service::Display), 7U, 7U)) return 6;
    return 0;
}

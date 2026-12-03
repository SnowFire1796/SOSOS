#include "sosos/input_router.hpp"
#include <cstdlib>
#include <iostream>

int main() {
    using namespace sosos::input;
    Router<4U> router(800U, 600U);
    if (!router.valid()) return 1;
    if (!router.register_client(10U, {10, 10, 300U, 200U}, 1U)) return 2;
    if (!router.register_client(20U, {100, 80, 300U, 200U}, 2U)) return 3;
    if (router.register_client(10U, {0, 0, 10U, 10U}, 3U)) return 4;
    if (router.register_client(30U, {790, 0, 20U, 20U}, 3U)) return 5;
    if (router.focus(99U) || router.focus(10U) == false) return 6;

    RoutedEvent routed{};
    InputEvent key{kEventVersion, EventType::Key, static_cast<uint8_t>('A'), 0U, 0U, 0, 0};
    if (!router.route(key, &routed) || routed.target_client != 10U) return 7;

    InputEvent move{kEventVersion, EventType::Mouse, 0U, 0U, 0U, 150, 100};
    if (!router.route(move, &routed) || routed.target_client != 20U ||
        router.focused() != 10U || router.captured() != 0U) return 8;
    InputEvent press{kEventVersion, EventType::Mouse, 0U, 1U, 0U, 0, 0};
    if (!router.route(press, &routed) || routed.target_client != 20U ||
        router.captured() != 20U || router.focused() != 20U) return 9;

    InputEvent drag{kEventVersion, EventType::Mouse, 0U, 1U, 0U, 500, 400};
    if (!router.route(drag, &routed) || routed.target_client != 20U ||
        router.pointer_x() != 650 || router.pointer_y() != 500) return 10;
    InputEvent release{kEventVersion, EventType::Mouse, 0U, 0U, 0U, 0, 0};
    if (!router.route(release, &routed) || routed.target_client != 20U ||
        router.captured() != 0U) return 11;

    if (!router.focus(10U) || !router.unregister_client(10U) ||
        router.focused() != 0U || router.unregister_client(10U)) return 12;
    if (!router.unregister_client(20U) || router.captured() != 0U) return 13;
    if (router.route(key, &routed)) return 14;
    InputEvent malformed{kEventVersion, EventType::Mouse, 1U, 0U, 0U, 0, 0};
    if (router.route(malformed, &routed)) return 15;
    std::cout << "PASS: focus-aware input routing, z-order hit testing, pointer capture, and teardown\n";
    return EXIT_SUCCESS;
}

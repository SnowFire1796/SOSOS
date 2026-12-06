#ifndef SOSOS_INPUT_ROUTER_HPP
#define SOSOS_INPUT_ROUTER_HPP
#include "sosos/input_protocol.hpp"
#include <stdint.h>

namespace sosos::input {
inline constexpr uint32_t kMaxClients = 32U;
inline constexpr uint32_t kNoClient = 0U;

struct Rect {
    int32_t x;
    int32_t y;
    uint32_t width;
    uint32_t height;
};
struct Client {
    uint32_t client_id;
    uint32_t z_order;
    Rect bounds;
    uint8_t active;
    uint8_t reserved[3];
};
struct RoutedEvent {
    uint32_t target_client;
    int32_t pointer_x;
    int32_t pointer_y;
    InputEvent event;
};

constexpr bool valid_rect(const Rect& r) noexcept {
    return r.x >= 0 && r.y >= 0 && r.width != 0U && r.height != 0U &&
        static_cast<uint64_t>(static_cast<uint32_t>(r.x)) + r.width <= INT32_MAX &&
        static_cast<uint64_t>(static_cast<uint32_t>(r.y)) + r.height <= INT32_MAX;
}
constexpr bool contains(const Rect& r, int32_t x, int32_t y) noexcept {
    return x >= r.x && y >= r.y &&
        static_cast<uint64_t>(static_cast<uint32_t>(x - r.x)) < r.width &&
        static_cast<uint64_t>(static_cast<uint32_t>(y - r.y)) < r.height;
}

// Policy-only router. It never reads hardware or sends IPC itself: the
// privileged input service owns this object and performs the returned IPC.
template <uint32_t Capacity = kMaxClients>
class Router {
    static_assert(Capacity > 0U && Capacity <= kMaxClients);
public:
    constexpr Router(uint32_t width, uint32_t height) noexcept
        : clients_{}, display_width_(width), display_height_(height),
          pointer_x_(0), pointer_y_(0), focused_client_(0U),
          capture_client_(0U), buttons_(0U) {}

    bool valid() const noexcept {
        return display_width_ != 0U && display_height_ != 0U &&
            display_width_ <= static_cast<uint32_t>(INT32_MAX) &&
            display_height_ <= static_cast<uint32_t>(INT32_MAX);
    }
    bool register_client(uint32_t client_id, Rect bounds, uint32_t z_order) noexcept {
        if (!valid() || client_id == 0U || !valid_rect(bounds) ||
            static_cast<uint64_t>(static_cast<uint32_t>(bounds.x)) + bounds.width > display_width_ ||
            static_cast<uint64_t>(static_cast<uint32_t>(bounds.y)) + bounds.height > display_height_)
            return false;
        if (find(client_id) != nullptr) return false;
        for (uint32_t i = 0U; i < Capacity; ++i) {
            if (clients_[i].active != 0U) continue;
            clients_[i] = {client_id, z_order, bounds, 1U, {0U, 0U, 0U}};
            return true;
        }
        return false;
    }
    bool unregister_client(uint32_t client_id) noexcept {
        Client* client = find(client_id);
        if (client == nullptr) return false;
        client->active = 0U;
        if (focused_client_ == client_id) focused_client_ = 0U;
        if (capture_client_ == client_id) {
            capture_client_ = 0U;
            buttons_ = 0U;
        }
        return true;
    }
    bool update_client(uint32_t client_id, Rect bounds, uint32_t z_order) noexcept {
        Client* client = find(client_id);
        if (client == nullptr || !valid_rect(bounds) ||
            static_cast<uint64_t>(static_cast<uint32_t>(bounds.x)) + bounds.width > display_width_ ||
            static_cast<uint64_t>(static_cast<uint32_t>(bounds.y)) + bounds.height > display_height_)
            return false;
        client->bounds = bounds;
        client->z_order = z_order;
        return true;
    }
    bool focus(uint32_t client_id) noexcept {
        if (find(client_id) == nullptr) return false;
        focused_client_ = client_id;
        return true;
    }
    uint32_t focused() const noexcept { return focused_client_; }
    uint32_t captured() const noexcept { return capture_client_; }
    int32_t pointer_x() const noexcept { return pointer_x_; }
    int32_t pointer_y() const noexcept { return pointer_y_; }

    bool route(const InputEvent& event, RoutedEvent* output) noexcept {
        if (output == nullptr || !sosos::input::valid(event) || !valid()) return false;
        uint32_t target = 0U;
        if (event.type == EventType::Key) {
            if (focused_client_ == 0U || find(focused_client_) == nullptr) return false;
            target = focused_client_;
        } else if (event.type == EventType::Mouse) {
            const int64_t next_x = static_cast<int64_t>(pointer_x_) + event.delta_x;
            const int64_t next_y = static_cast<int64_t>(pointer_y_) + event.delta_y;
            pointer_x_ = clamp(next_x, static_cast<int32_t>(display_width_ - 1U));
            pointer_y_ = clamp(next_y, static_cast<int32_t>(display_height_ - 1U));
            const uint8_t pressed = static_cast<uint8_t>(event.buttons & ~buttons_);
            const uint8_t released = static_cast<uint8_t>(buttons_ & ~event.buttons);
            if (pressed != 0U && capture_client_ == 0U) {
                const Client* hit = hit_test(pointer_x_, pointer_y_);
                if (hit != nullptr) {
                    capture_client_ = hit->client_id;
                    focused_client_ = hit->client_id;
                }
            }
            target = capture_client_ != 0U ? capture_client_ : hit_client(pointer_x_, pointer_y_);
            buttons_ = event.buttons;
            if (target == 0U) return false;
            *output = {target, pointer_x_, pointer_y_, event};
            if (released != 0U && event.buttons == 0U) capture_client_ = 0U;
            return true;
        } else {
            return false;
        }
        *output = {target, pointer_x_, pointer_y_, event};
        return true;
    }
private:
    Client clients_[Capacity];
    uint32_t display_width_;
    uint32_t display_height_;
    int32_t pointer_x_;
    int32_t pointer_y_;
    uint32_t focused_client_;
    uint32_t capture_client_;
    uint8_t buttons_;

    static int32_t clamp(int64_t value, int32_t maximum) noexcept {
        if (value < 0) return 0;
        if (value > maximum) return maximum;
        return static_cast<int32_t>(value);
    }
    Client* find(uint32_t client_id) noexcept {
        for (uint32_t i = 0U; i < Capacity; ++i)
            if (clients_[i].active != 0U && clients_[i].client_id == client_id) return &clients_[i];
        return nullptr;
    }
    const Client* hit_test(int32_t x, int32_t y) const noexcept {
        const Client* best = nullptr;
        for (uint32_t i = 0U; i < Capacity; ++i) {
            const Client& client = clients_[i];
            if (client.active == 0U || !contains(client.bounds, x, y)) continue;
            if (best == nullptr || client.z_order > best->z_order) best = &client;
        }
        return best;
    }
    uint32_t hit_client(int32_t x, int32_t y) const noexcept {
        const Client* client = hit_test(x, y);
        return client == nullptr ? 0U : client->client_id;
    }
};
}
#endif

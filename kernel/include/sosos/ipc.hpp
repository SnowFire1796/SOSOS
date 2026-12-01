#ifndef SOSOS_IPC_HPP
#define SOSOS_IPC_HPP
#include <stdint.h>
namespace sosos::ipc {
inline constexpr uint32_t kPayloadBytes = 64U;
enum Right : uint8_t { Send = 1U, Receive = 2U, Transfer = 4U, Cancel = 8U };
struct Message {
    uint64_t sender;
    uint32_t message_id;
    uint16_t length;
    uint16_t flags;
    uint8_t payload[kPayloadBytes];
};
constexpr bool valid_message(const Message& message) noexcept {
    return message.length <= kPayloadBytes;
}
constexpr bool permits(uint8_t rights, Right requested) noexcept {
    return (rights & static_cast<uint8_t>(requested)) != 0U;
}
template <uint32_t Capacity> class Mailbox {
    static_assert(Capacity > 0U, "mailbox capacity must be nonzero");
public:
    constexpr Mailbox() noexcept : head_(0U), tail_(0U), count_(0U) {}
    bool send(const Message& message) noexcept {
        if (!valid_message(message) || count_ == Capacity) return false;
        messages_[tail_] = message;
        tail_ = (tail_ + 1U) % Capacity;
        ++count_;
        return true;
    }
    bool receive(Message* output) noexcept {
        if (output == nullptr || count_ == 0U) return false;
        *output = messages_[head_];
        head_ = (head_ + 1U) % Capacity;
        --count_;
        return true;
    }
    void reset() noexcept { head_=0U;tail_=0U;count_=0U; }
    constexpr uint32_t size() const noexcept { return count_; }
    constexpr bool empty() const noexcept { return count_ == 0U; }
    constexpr bool full() const noexcept { return count_ == Capacity; }
private:
    Message messages_[Capacity]{};
    uint32_t head_;
    uint32_t tail_;
    uint32_t count_;
};
uint64_t create_endpoint() noexcept;
uint64_t create_endpoint_for(uint32_t process_id,uint8_t rights) noexcept;
bool grant(uint64_t endpoint, uint32_t process_id, uint8_t rights) noexcept;
bool send(uint64_t endpoint, uint32_t process_id, const Message& message) noexcept;
bool receive(uint64_t endpoint, uint32_t process_id, Message* message) noexcept;
bool register_receiver_wait(uint64_t endpoint,uint32_t process_id,uint64_t timeout_ticks) noexcept;
bool register_sender_wait(uint64_t endpoint,uint32_t process_id,uint64_t timeout_ticks) noexcept;
bool transfer(uint64_t endpoint,uint32_t from_process,uint32_t to_process,uint8_t rights) noexcept;
bool cancel_wait(uint64_t endpoint,uint32_t actor_process,uint32_t target_process) noexcept;
void tick() noexcept;
bool revoke(uint64_t endpoint,uint32_t actor_process,uint32_t target_process) noexcept;
bool close_endpoint(uint64_t endpoint) noexcept;
void process_cleanup(uint32_t process_id) noexcept;
bool initialize_test_channel(uint32_t sender_pid, uint32_t receiver_pid,
                             uint64_t* endpoint_out) noexcept;
}
#endif

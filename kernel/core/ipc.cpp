#include "sosos/ipc.hpp"
#include "sosos/kernel.hpp"

namespace sosos::ipc {
namespace {
constexpr uint32_t kEndpointCapacity = 4U;
constexpr uint32_t kGrantCapacity = 8U;
struct Endpoint { bool used; uint32_t generation; uint64_t handle; Mailbox<8U> mailbox; };
struct Grant { bool used; uint64_t endpoint; uint32_t process_id; uint8_t rights; };
Endpoint endpoints[kEndpointCapacity]{};
Grant grants[kGrantCapacity]{};
uint64_t test_endpoint = 0U;

Endpoint* find_endpoint(uint64_t handle) noexcept {
    for (uint32_t i=0U;i<kEndpointCapacity;++i)
        if (endpoints[i].used && endpoints[i].handle==handle) return &endpoints[i];
    return nullptr;
}
uint8_t rights_for(uint64_t endpoint, uint32_t process_id) noexcept {
    for (uint32_t i=0U;i<kGrantCapacity;++i)
        if (grants[i].used && grants[i].endpoint==endpoint &&
            grants[i].process_id==process_id) return grants[i].rights;
    return 0U;
}
}
uint64_t create_endpoint() noexcept {
    for (uint32_t i=0U;i<kEndpointCapacity;++i) {
        if (endpoints[i].used) continue;
        Endpoint& endpoint=endpoints[i];
        if (endpoint.generation==0U) endpoint.generation=1U;
        endpoint.used=true;
        endpoint.handle=(static_cast<uint64_t>(endpoint.generation)<<32U) |
                        (static_cast<uint64_t>(i)+1ULL);
        return endpoint.handle;
    }
    return 0U;
}
bool grant(uint64_t endpoint, uint32_t process_id, uint8_t rights) noexcept {
    if (find_endpoint(endpoint)==nullptr || process_id==0U ||
        (rights & static_cast<uint8_t>(~(Send|Receive|Transfer)))!=0U || rights==0U) return false;
    for (uint32_t i=0U;i<kGrantCapacity;++i) {
        if (grants[i].used && grants[i].endpoint==endpoint &&
            grants[i].process_id==process_id) { grants[i].rights=rights; return true; }
    }
    for (uint32_t i=0U;i<kGrantCapacity;++i) {
        if (!grants[i].used) {
            grants[i]={true,endpoint,process_id,rights}; return true;
        }
    }
    return false;
}
bool send(uint64_t endpoint, uint32_t process_id, const Message& message) noexcept {
    Endpoint* target=find_endpoint(endpoint);
    if (target==nullptr || !permits(rights_for(endpoint,process_id),Send) ||
        !valid_message(message)) return false;
    return target->mailbox.send(message);
}
bool receive(uint64_t endpoint, uint32_t process_id, Message* message) noexcept {
    Endpoint* target=find_endpoint(endpoint);
    if (target==nullptr || !permits(rights_for(endpoint,process_id),Receive)) return false;
    return target->mailbox.receive(message);
}
bool initialize_test_channel(uint32_t sender_pid, uint32_t receiver_pid,
                             uint64_t* endpoint_out) noexcept {
    if (endpoint_out==nullptr || sender_pid==0U || receiver_pid==0U) return false;
    test_endpoint=create_endpoint();
    if (test_endpoint==0U ||
        !grant(test_endpoint,sender_pid,Send) ||
        !grant(test_endpoint,receiver_pid,Receive)) return false;
    *endpoint_out=test_endpoint;
    return true;
}
}

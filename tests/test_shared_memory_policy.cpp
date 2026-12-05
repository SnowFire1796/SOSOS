#include "sosos/shared_memory_policy.hpp"
#include <cassert>
#include <cstdint>
int main() {
    using sosos::shared_memory::pin_authorized;
    assert(!pin_authorized(0U,true));
    assert(!pin_authorized(10U,false)); // owner cannot pin without a live mapping
    assert(pin_authorized(10U,true));   // mapped owner
    assert(pin_authorized(20U,true));   // recipient map remains valid after grant consumption
    assert(!pin_authorized(20U,false));// ungranted, unmapped process is denied
}

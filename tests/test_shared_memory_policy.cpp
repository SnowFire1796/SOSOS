#include "sosos/shared_memory_policy.hpp"
#include <cassert>
#include <cstdint>
int main() {
    using sosos::shared_memory::pin_authorized;
    assert(!pin_authorized(10U,0U,true));
    assert(pin_authorized(10U,10U,false)); // owner may pin its own object
    assert(pin_authorized(10U,20U,true));  // recipient map survives one-shot grant consumption
    assert(!pin_authorized(10U,20U,false)); // ungranted, unmapped process is denied
    assert(!pin_authorized(10U,30U,false));
}

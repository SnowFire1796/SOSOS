#include "sosos/ata_flush_policy.hpp"
#include <cassert>
using sososos = sosos::storage::ata;
int main() {
    constexpr uint16_t valid = 0x4000U;
    auto p = sososos::decode_flush_policy(0x1000U, static_cast<uint16_t>(valid | 0x1000U), 0x0020U, valid);
    assert(p.flush_cache && p.flush_cache_ext && !p.write_cache_disabled);
    p = sososos::decode_flush_policy(0x1000U, valid, 0x0020U, valid);
    assert(p.flush_cache && !p.flush_cache_ext && !p.write_cache_disabled);
    p = sososos::decode_flush_policy(0U, valid, 0U, valid);
    assert(!p.flush_cache && !p.flush_cache_ext && p.write_cache_disabled);
    p = sososos::decode_flush_policy(0x1000U, 0U, 0U, 0U);
    assert(!p.flush_cache && !p.flush_cache_ext && !p.write_cache_disabled);
    p = sososos::decode_flush_policy(0U, valid, 0x0020U, valid);
    assert(!p.flush_cache && !p.flush_cache_ext && !p.write_cache_disabled);
}

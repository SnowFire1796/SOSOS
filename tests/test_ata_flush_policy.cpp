#include "sosos/ata_flush_policy.hpp"
#include <cassert>
namespace ata = sosos::storage::ata;
int main() {
    constexpr uint16_t valid = 0x4000U;
    // Word 83 bit 12 is FLUSH CACHE; bit 13 is FLUSH CACHE EXT.
    // Word 82 bit 12 is WRITE BUFFER and must not affect flush detection.
    auto p = ata::decode_flush_policy(0x1000U,
        static_cast<uint16_t>(valid | 0x3000U), 0x0020U, valid);
    assert(p.flush_cache && p.flush_cache_ext && !p.write_cache_disabled);

    p = ata::decode_flush_policy(0U,
        static_cast<uint16_t>(valid | 0x1000U), 0x0020U, valid);
    assert(p.flush_cache && !p.flush_cache_ext && !p.write_cache_disabled);

    p = ata::decode_flush_policy(0U,
        static_cast<uint16_t>(valid | 0x2000U), 0U, valid);
    assert(!p.flush_cache && p.flush_cache_ext && p.write_cache_disabled);

    p = ata::decode_flush_policy(0x1000U, valid, 0x0020U, valid);
    assert(!p.flush_cache && !p.flush_cache_ext && !p.write_cache_disabled);

    p = ata::decode_flush_policy(0U, 0U, 0U, 0U);
    assert(!p.flush_cache && !p.flush_cache_ext && !p.write_cache_disabled);

    // Invalid IDENTIFY validity bits invalidate both command and enabled words.
    p = ata::decode_flush_policy(0U, 0x3000U, 0U, 0x0020U);
    assert(!p.flush_cache && !p.flush_cache_ext && !p.write_cache_disabled);
}

#include "sosos/address_space.hpp"
#include <cassert>
using namespace sosos::memory;
int main() {
 const Mapping a{0x10000ULL,0x200000ULL,2ULL,MappingAccess::ReadWrite};
 const Mapping b{0x12000ULL,0x300000ULL,1ULL,MappingAccess::ReadOnly};
 const Mapping c{0x20000ULL,0x400000ULL,1ULL,MappingAccess::ReadExecute};
 assert(valid_user_mapping(a)); assert(valid_user_mapping(b)); assert(overlaps(a,b));
 assert(!overlaps(a,c)); assert(!user_range(kUserMax,2ULL));
 assert(!valid_user_mapping({0x10001ULL,0x200000ULL,1ULL,MappingAccess::ReadOnly}));
 assert(!valid_user_mapping({0x10000ULL,0x200001ULL,1ULL,MappingAccess::ReadOnly}));
}

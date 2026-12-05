#ifndef SOSOS_ADDRESS_SPACE_HPP
#define SOSOS_ADDRESS_SPACE_HPP
#include <stdint.h>
namespace sosos {
using AddressSpaceHandle=uint64_t;
inline constexpr uint64_t kInvalidAddressSpace=0ULL;
bool address_space_init() noexcept;
AddressSpaceHandle address_space_create() noexcept;
bool address_space_mark_process_owned(AddressSpaceHandle handle) noexcept;
bool address_space_destroy(AddressSpaceHandle handle) noexcept;
bool address_space_activate(AddressSpaceHandle handle) noexcept;
bool address_space_activate_kernel() noexcept;
bool address_space_sync_kernel_mappings(AddressSpaceHandle handle) noexcept;
uint64_t address_space_kernel_root() noexcept;
bool address_space_allocate_page(AddressSpaceHandle handle,uint64_t virtual_address,
                                 uint64_t permissions,uint64_t* physical_out=nullptr) noexcept;
bool address_space_unmap_page(AddressSpaceHandle handle,uint64_t virtual_address) noexcept;
bool address_space_protect_page(AddressSpaceHandle handle,uint64_t virtual_address,
                                uint64_t permissions) noexcept;
bool address_space_translate(AddressSpaceHandle handle,uint64_t virtual_address,
                             uint64_t* physical_out,uint64_t* permissions_out=nullptr) noexcept;
bool address_space_copy_from_user(AddressSpaceHandle handle,void* destination,
                                  uint64_t source,uint64_t length) noexcept;
bool address_space_copy_to_user(AddressSpaceHandle handle,uint64_t destination,
                                const void* source,uint64_t length) noexcept;
uint64_t address_space_shared_create(uint32_t owner_pid,uint32_t page_count) noexcept;
bool address_space_shared_map(uint64_t shared_handle,uint32_t caller_pid,uint32_t target_pid,
                              AddressSpaceHandle target,uint64_t virtual_base,
                              uint64_t permissions) noexcept;
bool address_space_shared_grant(uint64_t shared_handle,uint32_t owner_pid,uint32_t target_pid) noexcept;
bool address_space_shared_revoke(uint64_t shared_handle,uint32_t owner_pid) noexcept;
bool address_space_shared_pin(uint64_t shared_handle,uint32_t caller_pid) noexcept;
bool address_space_shared_unpin(uint64_t shared_handle,uint32_t caller_pid) noexcept;
bool address_space_shared_info(uint64_t shared_handle,uint32_t process_id,
                               uint64_t* mapping_base,uint32_t* page_count,
                               uint32_t* owner_pid) noexcept;
bool address_space_shared_cleanup_process(uint32_t process_id) noexcept;
}
namespace sosos::memory {
inline constexpr uint64_t kPageSize=4096ULL;
inline constexpr uint64_t kUserMin=0x10000ULL;
inline constexpr uint64_t kUserMax=0x00007FFFFFFFFFFFULL;
enum class MappingAccess:uint8_t { ReadOnly,ReadWrite,ReadExecute };
struct Mapping { uint64_t virtual_base;uint64_t physical_base;uint64_t page_count;MappingAccess access; };
constexpr bool aligned(uint64_t value) noexcept { return (value&(kPageSize-1ULL))==0ULL; }
constexpr bool user_range(uint64_t base,uint64_t length) noexcept {
 if(length==0ULL) return base==0ULL||(base>=kUserMin&&base<=kUserMax);
 return base>=kUserMin&&base<=kUserMax&&length-1ULL<=kUserMax-base;
}
constexpr bool valid_user_mapping(const Mapping& m) noexcept {
 if(!aligned(m.virtual_base)||!aligned(m.physical_base)||m.page_count==0ULL||
    m.page_count>UINT64_MAX/kPageSize) return false;
 const uint64_t bytes=m.page_count*kPageSize;
 if(!user_range(m.virtual_base,bytes)||m.physical_base>UINT64_MAX-(bytes-1ULL)) return false;
 return m.access==MappingAccess::ReadOnly||m.access==MappingAccess::ReadWrite||
        m.access==MappingAccess::ReadExecute;
}
constexpr bool overlaps(const Mapping& a,const Mapping& b) noexcept {
 if(!valid_user_mapping(a)||!valid_user_mapping(b)) return true;
 const uint64_t ae=a.virtual_base+a.page_count*kPageSize;
 const uint64_t be=b.virtual_base+b.page_count*kPageSize;
 return a.virtual_base<be&&b.virtual_base<ae;
}
}
#endif

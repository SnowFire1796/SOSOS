#ifndef SOSOS_USER_ABI_HPP
#define SOSOS_USER_ABI_HPP
#include <stdint.h>
namespace sosos::user_abi {
inline constexpr uint32_t kVersion = 1U;
inline constexpr uint32_t kIdentityPermissionViewProcesses=1U<<3U;
inline constexpr uint64_t kUserAddressMin = 64ULL * 1024ULL * 1024ULL * 1024ULL;
inline constexpr uint64_t kUserAddressMax = 65ULL * 1024ULL * 1024ULL * 1024ULL - 1ULL;
inline constexpr uint64_t kSyscallCount = 49ULL;
enum class Syscall : uint64_t {
    Exit = 0U, Yield = 1U, ConsoleWrite = 2U, IpcSend = 3U, IpcReceive = 4U, WaitProcess = 5U, IpcTransfer = 6U, ReapProcess = 7U, ProcessSpawn = 8U, IpcSendTimed = 9U, IpcReceiveTimed = 10U, IpcCancel = 11U, ProcessSpawnSos = 12U, EndpointCreate = 13U, ProcessGetId = 14U, ProcessStatus = 15U, ConsoleRead = 16U, ProcessList = 17U, StorageGrant = 18U, BlockInfo = 19U, BlockRead = 20U, BlockWrite = 21U, BlockFlush = 22U, ProcessSelfId = 23U, InputGrant = 24U, KeyboardRead = 25U, IpcRevoke = 26U, MouseRead = 27U, SharedCreate = 28U, SharedMap = 29U, SharedRevoke = 30U, DisplayGrant = 31U, DisplayInfo = 32U, DisplayPresent = 33U, IpcReceiveFrom = 34U, SharedInfo = 35U, SharedGrant = 36U, ProcessAlive = 37U, IdentitySet = 38U, IdentityGet = 39U, PermissionCheck = 40U, DisplayPresentRect = 41U, EntropyGet = 42U, IdentitySetUser = 43U, SharedPin = 44U, SharedUnpin = 45U, ProcessSpawnSosSuspended = 46U, ProcessResume = 47U, ProcessTerminate = 48U
};
struct BlockInfo { uint64_t sector_count;uint32_t sector_size;uint32_t reserved; };
// Raw USB HID report deltas; the Input service forwards the device's screen-space direction.
struct MouseReport { uint8_t buttons;int8_t delta_x;int8_t delta_y;uint8_t reserved; };
struct DisplayInfo { uint32_t width;uint32_t height;uint32_t stride_pixels;uint32_t format; };
struct IpcSenderInfo { uint32_t process_id;uint32_t reserved; };
struct SharedInfo { uint64_t mapping_base;uint32_t page_count;uint32_t owner_pid; };
struct ProcessIdentity { uint32_t user_id;uint32_t group_id;uint32_t permissions;uint8_t role;uint8_t reserved[3]; };
inline constexpr uint8_t kIdentityRoleSessionControl=4U;
struct SyscallFrame { uint64_t number; uint64_t arg0; uint64_t arg1; uint64_t arg2; uint64_t arg3; uint64_t arg4; uint64_t arg5; };
struct ReturnContext { uint64_t instruction_pointer; uint64_t stack_pointer; uint64_t rflags; };
inline constexpr uint64_t kRflagsCarry=1ULL<<0U, kRflagsParity=1ULL<<2U, kRflagsAdjust=1ULL<<4U, kRflagsZero=1ULL<<6U, kRflagsSign=1ULL<<7U, kRflagsOverflow=1ULL<<11U, kRflagsInterruptEnable=1ULL<<9U, kRflagsReservedOne=1ULL<<1U;
inline constexpr uint64_t kUserRflagsArithmeticMask=kRflagsCarry|kRflagsParity|kRflagsAdjust|kRflagsZero|kRflagsSign|kRflagsOverflow;
constexpr bool is_user_address(uint64_t address) noexcept { return address>=kUserAddressMin && address<=kUserAddressMax; }
constexpr bool is_user_range(uint64_t address,uint64_t size) noexcept { if(size==0U)return address==0U||is_user_address(address);if(!is_user_address(address))return false;return size-1U<=kUserAddressMax-address; }
constexpr uint64_t sanitize_user_rflags(uint64_t flags) noexcept { return (flags&kUserRflagsArithmeticMask)|kRflagsInterruptEnable|kRflagsReservedOne; }
constexpr bool valid_return_context(const ReturnContext& context) noexcept { return is_user_address(context.instruction_pointer)&&is_user_address(context.stack_pointer)&&(context.stack_pointer&0xFULL)==0U; }
constexpr bool is_known_syscall(uint64_t number) noexcept { return number<kSyscallCount; }
static_assert(sizeof(BlockInfo)==16U);
static_assert(sizeof(MouseReport)==4U);
static_assert(sizeof(DisplayInfo)==16U);
static_assert(sizeof(SyscallFrame)==7U*sizeof(uint64_t));
static_assert(__builtin_offsetof(SyscallFrame,number)==0U);
static_assert(__builtin_offsetof(SyscallFrame,arg0)==8U);
static_assert(__builtin_offsetof(SyscallFrame,arg5)==48U);
static_assert(sizeof(ReturnContext)==3U*sizeof(uint64_t));
}
#endif

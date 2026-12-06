#ifndef SOSOS_ACCOUNT_HPP
#define SOSOS_ACCOUNT_HPP
#include <stdint.h>
namespace sosos::identity {
enum class Role:uint8_t { Administrator=1U,Standard=2U,Guest=3U };
enum class Permission:uint32_t {
 ReadFiles=1U<<0U,WriteFiles=1U<<1U,LaunchApps=1U<<2U,ViewProcesses=1U<<3U,
 ManageProcesses=1U<<4U,ChangeSettings=1U<<5U,ManageUsers=1U<<6U,
 InstallSoftware=1U<<7U,Shutdown=1U<<8U,ReadSystemLogs=1U<<9U
};
inline constexpr uint32_t kKnownPermissions=(1U<<10U)-1U;
struct AccountRecord {
 uint32_t id;Role role;uint8_t enabled;uint8_t locked;uint16_t reserved;
 uint32_t permissions;char username[32];
};
constexpr bool valid_username(const char* name) noexcept {
 if(name==nullptr)return false;uint32_t length=0U;
 for(;length<32U&&name[length]!='\0';++length){
  const char c=name[length];
  if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='.'||c=='_'||c=='-'))return false;
 }
 return length>0U&&length<32U;
}
constexpr bool valid_account(const AccountRecord& a) noexcept {
 return a.id!=0U&&a.id!=65534U&&(a.role==Role::Administrator||a.role==Role::Standard||a.role==Role::Guest)&&
  a.enabled<=1U&&a.locked<=1U&&a.reserved==0U&&(a.permissions&~kKnownPermissions)==0U&&
  valid_username(a.username);
}
constexpr bool has_permission(const AccountRecord& a,Permission p) noexcept {
 const uint32_t bit=static_cast<uint32_t>(p);
 return valid_account(a)&&a.enabled==1U&&a.locked==0U&&bit!=0U&&
  (bit&(bit-1U))==0U&&(a.permissions&bit)!=0U;
}
constexpr uint32_t default_permissions(Role role) noexcept {
 constexpr uint32_t read=static_cast<uint32_t>(Permission::ReadFiles);
 constexpr uint32_t write=static_cast<uint32_t>(Permission::WriteFiles);
 constexpr uint32_t launch=static_cast<uint32_t>(Permission::LaunchApps);
 constexpr uint32_t view=static_cast<uint32_t>(Permission::ViewProcesses);
 constexpr uint32_t settings=static_cast<uint32_t>(Permission::ChangeSettings);
 if(role==Role::Administrator)return kKnownPermissions;
 if(role==Role::Standard)return read|write|launch|view|settings;
 if(role==Role::Guest)return read|launch;
 return 0U;
}
inline const AccountRecord* find_by_id(const AccountRecord* accounts,uint32_t count,
                                       uint32_t id) noexcept {
 if(accounts==nullptr||id==0U)return nullptr;
 for(uint32_t i=0U;i<count;++i)if(accounts[i].id==id)return &accounts[i];
 return nullptr;
}
inline const AccountRecord* find_by_username(const AccountRecord* accounts,uint32_t count,
                                             const char* username) noexcept {
 if(accounts==nullptr||!valid_username(username))return nullptr;
 for(uint32_t i=0U;i<count;++i){
  uint32_t j=0U;while(j<32U&&accounts[i].username[j]==username[j]&&username[j]!='\0')++j;
  if(j<32U&&accounts[i].username[j]=='\0'&&username[j]=='\0')return &accounts[i];
 }
 return nullptr;
}
}
#endif

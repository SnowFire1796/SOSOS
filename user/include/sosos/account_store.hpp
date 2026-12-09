#ifndef SOSOS_ACCOUNT_STORE_HPP
#define SOSOS_ACCOUNT_STORE_HPP
#include "sosos/account.hpp"
#include <stdint.h>
namespace sosos::identity {
inline constexpr uint32_t kAccountStoreVersion=1U;
inline constexpr uint32_t kMaxAccounts=32U;
inline constexpr uint32_t kVerifierBytes=128U;
inline constexpr uint32_t kMinimumPasswordBytes=8U;
inline constexpr uint32_t kMaximumPasswordBytes=128U;
inline constexpr bool valid_new_password_length(uint32_t bytes) noexcept {
 return bytes>=kMinimumPasswordBytes&&bytes<=kMaximumPasswordBytes;
}
inline constexpr bool valid_initial_account_role(Role role) noexcept {
 return role==Role::Administrator;
}
// The Ring 3 verifier has a fixed 24 MiB scratch mapping; persisted PHC costs
// must never exceed the memory the runtime can actually provide.
inline constexpr uint32_t kVerifierMaxMemoryKiB=24576U;
inline constexpr uint32_t kAccountRecordBytes=172U;
inline constexpr uint32_t kAccountStoreHeaderBytes=16U;
inline constexpr uint32_t kAccountStoreMaxBytes=kAccountStoreHeaderBytes+
 kMaxAccounts*kAccountRecordBytes+8U;
struct StoredAccount { AccountRecord account;char verifier_phc[kVerifierBytes]; };
struct AccountDatabase {
 uint32_t next_id;
 uint32_t count;
 StoredAccount accounts[kMaxAccounts];
};
using CredentialVerifyFn=bool(*)(void* context,const uint8_t* password,uint32_t password_bytes,
                                  const char* phc,uint32_t phc_bytes) noexcept;
constexpr uint32_t serialized_size(uint32_t count) noexcept {
 return count>kMaxAccounts?0U:kAccountStoreHeaderBytes+count*kAccountRecordBytes+8U;
}
inline uint32_t string_length(const char* text,uint32_t capacity) noexcept {
 if(text==nullptr)return capacity;
 uint32_t i=0U;while(i<capacity&&text[i]!='\0')++i;return i;
}
inline bool valid_verifier_phc(const char* phc) noexcept {
 if(phc==nullptr)return false;
 constexpr char prefix[]="$argon2id$v=19$m=";
 uint32_t i=0U;for(;i<sizeof(prefix)-1U;++i)if(phc[i]!=prefix[i])return false;
 const uint32_t length=string_length(phc,kVerifierBytes);
 if(length<52U||length>=kVerifierBytes)return false;
 auto number=[&](uint32_t* value) noexcept -> bool {
  if(value==nullptr)return false;
  uint32_t parsed=0U,digits=0U;
  while(i<length&&phc[i]>='0'&&phc[i]<='9'){
   const uint32_t digit=static_cast<uint32_t>(phc[i]-'0');
   if(parsed>(UINT32_MAX-digit)/10U)return false;
   parsed=parsed*10U+digit;++i;++digits;
  }
  if(digits==0U)return false;*value=parsed;return true;
 };
 uint32_t memory_kib=0U,iterations=0U,lanes=0U;
 if(!number(&memory_kib)||i+3U>length||phc[i++]!=','||phc[i++]!='t'||phc[i++]!='='||
    !number(&iterations)||i+3U>length||phc[i++]!=','||phc[i++]!='p'||phc[i++]!='='||
    !number(&lanes)||i>=length||phc[i++]!='$')return false;
 if(memory_kib<8192U||memory_kib>kVerifierMaxMemoryKiB||iterations==0U||iterations>6U||
    lanes==0U||lanes>4U||memory_kib<8U*lanes)return false;
 const uint32_t salt_start=i;
 while(i<length&&phc[i]!='$'){
  const char c=phc[i];
  if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='+'||c=='/'||c=='='))return false;
  if(c=='='&&i+2U<length&&phc[i+1U]!='$')return false;
  ++i;
 }
 if(i-salt_start<11U||i-salt_start>64U||i>=length)return false;
 ++i;const uint32_t hash_start=i;
 while(i<length){
  const char c=phc[i];
  if(!((c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='+'||c=='/'||c=='='))return false;
  if(c=='='&&i+1U<length)return false;
  ++i;
 }
 return i-hash_start>=22U&&i-hash_start<=86U;
}
inline bool valid_stored_account(const StoredAccount& entry) noexcept {
 if(!valid_account(entry.account)||entry.account.id==UINT32_MAX||string_length(entry.verifier_phc,kVerifierBytes)>=kVerifierBytes)return false;
 const uint32_t length=string_length(entry.verifier_phc,kVerifierBytes);
 return entry.account.enabled==0U?length==0U||valid_verifier_phc(entry.verifier_phc):
        valid_verifier_phc(entry.verifier_phc);
}
inline void initialize(AccountDatabase* database) noexcept {
 if(database==nullptr)return;
 *database={};database->next_id=1U;
}
// First-run enrollment is permitted only for the exact factory state: one
// disabled guest account, no verifier, and no other account records. This is
// deliberately narrower than "there is no administrator".
inline bool initial_administrator_setup_available(const AccountDatabase& database) noexcept {
 if(database.count!=1U||database.next_id==0U||database.next_id==UINT32_MAX)
  return false;
 const StoredAccount& guest=database.accounts[0];
 return valid_stored_account(guest)&&guest.account.role==Role::Guest&&
  guest.account.enabled==0U&&guest.account.locked==0U&&
  guest.account.permissions==default_permissions(Role::Guest)&&
  string_length(guest.verifier_phc,kVerifierBytes)==0U&&
  guest.account.username[0]=='g'&&guest.account.username[1]=='u'&&
  guest.account.username[2]=='e'&&guest.account.username[3]=='s'&&
  guest.account.username[4]=='t'&&guest.account.username[5]=='\0';
}
inline const StoredAccount* find_account(const AccountDatabase& database,uint32_t id) noexcept {
 if(id==0U||database.count>kMaxAccounts)return nullptr;
 for(uint32_t i=0U;i<database.count;++i)if(database.accounts[i].account.id==id)return &database.accounts[i];
 return nullptr;
}
inline const StoredAccount* find_username(const AccountDatabase& database,const char* username) noexcept {
 if(database.count>kMaxAccounts)return nullptr;
 for(uint32_t i=0U;i<database.count;++i)
  if(find_by_username(&database.accounts[i].account,1U,username)!=nullptr)return &database.accounts[i];
 return nullptr;
}
inline bool upsert(AccountDatabase* database,const StoredAccount& entry) noexcept {
 if(database==nullptr||database->count>kMaxAccounts||!valid_stored_account(entry))return false;
 uint32_t existing=UINT32_MAX;
 for(uint32_t i=0U;i<database->count;++i){
  const AccountRecord& current=database->accounts[i].account;
  if(current.id==entry.account.id)existing=i;
  else if(find_by_username(&current,1U,entry.account.username)!=nullptr)return false;
 }
 if(existing!=UINT32_MAX){database->accounts[existing]=entry;return true;}
 if(database->count==kMaxAccounts)return false;
 database->accounts[database->count++]=entry;
 if(entry.account.id>=database->next_id)database->next_id=entry.account.id==UINT32_MAX?UINT32_MAX:entry.account.id+1U;
 return true;
}
inline bool remove_account(AccountDatabase* database,uint32_t id) noexcept {
 if(database==nullptr||id==0U||database->count>kMaxAccounts)return false;
 for(uint32_t i=0U;i<database->count;++i)if(database->accounts[i].account.id==id){
  for(uint32_t j=i+1U;j<database->count;++j)database->accounts[j-1U]=database->accounts[j];
  database->accounts[--database->count]={};return true;
 }
 return false;
}
constexpr bool can_manage_accounts(const AccountRecord& actor) noexcept {
 return actor.role==Role::Administrator&&has_permission(actor,Permission::ManageUsers);
}
inline bool authenticate(const AccountDatabase& database,const char* username,
                         const uint8_t* password,uint32_t password_bytes,
                         CredentialVerifyFn verifier,void* context,
                         AccountRecord* authenticated) noexcept {
 if(verifier==nullptr||password==nullptr||password_bytes==0U||authenticated==nullptr)return false;
 const StoredAccount* entry=find_username(database,username);
 if(entry==nullptr||!valid_stored_account(*entry)||entry->account.enabled==0U||
    entry->account.locked!=0U)return false;
 const uint32_t phc_bytes=string_length(entry->verifier_phc,kVerifierBytes);
 if(!verifier(context,password,password_bytes,entry->verifier_phc,phc_bytes))return false;
 *authenticated=entry->account;return true;
}
inline void write_u32(uint8_t* output,uint32_t value) noexcept {
 output[0]=static_cast<uint8_t>(value);output[1]=static_cast<uint8_t>(value>>8U);
 output[2]=static_cast<uint8_t>(value>>16U);output[3]=static_cast<uint8_t>(value>>24U);
}
inline uint32_t read_u32(const uint8_t* input) noexcept {
 return static_cast<uint32_t>(input[0])|(static_cast<uint32_t>(input[1])<<8U)|
  (static_cast<uint32_t>(input[2])<<16U)|(static_cast<uint32_t>(input[3])<<24U);
}
inline uint32_t checksum(const uint8_t* bytes,uint32_t length) noexcept {
 uint32_t value=2166136261U;
 for(uint32_t i=0U;i<length;++i){value^=bytes[i];value*=16777619U;}
 return value;
}
inline bool encode(const AccountDatabase& database,uint8_t* output,uint32_t capacity,
                   uint32_t* written) noexcept {
 if(output==nullptr||written==nullptr||database.count>kMaxAccounts||database.next_id==0U)return false;
 const uint32_t total=serialized_size(database.count);
 if(total==0U||capacity<total)return false;
 const uint8_t magic[8U]={'S','O','S','A','C','C','T','1'};
 for(uint32_t i=0U;i<8U;++i)output[i]=magic[i];
 write_u32(output+8U,kAccountStoreVersion);write_u32(output+12U,database.count);
 uint32_t cursor=kAccountStoreHeaderBytes;
 for(uint32_t i=0U;i<database.count;++i){
  const StoredAccount& entry=database.accounts[i];if(!valid_stored_account(entry))return false;
  const AccountRecord& a=entry.account;
  write_u32(output+cursor,a.id);cursor+=4U;
  output[cursor++]=static_cast<uint8_t>(a.role);output[cursor++]=a.enabled;
  output[cursor++]=a.locked;output[cursor++]=0U;
  write_u32(output+cursor,a.permissions);cursor+=4U;
  for(uint32_t j=0U;j<32U;++j)output[cursor++]=static_cast<uint8_t>(a.username[j]);
  for(uint32_t j=0U;j<kVerifierBytes;++j)output[cursor++]=static_cast<uint8_t>(entry.verifier_phc[j]);
 }
 write_u32(output+cursor,database.next_id);cursor+=4U;
 const uint32_t digest=checksum(output,cursor);
 write_u32(output+cursor,digest);cursor+=4U;
 *written=cursor;return cursor==total;
}
inline bool decode(const uint8_t* bytes,uint32_t length,AccountDatabase* output) noexcept {
 if(bytes==nullptr||output==nullptr||length<kAccountStoreHeaderBytes+8U)return false;
 const uint8_t magic[8U]={'S','O','S','A','C','C','T','1'};
 for(uint32_t i=0U;i<8U;++i)if(bytes[i]!=magic[i])return false;
 if(read_u32(bytes+8U)!=kAccountStoreVersion)return false;
 const uint32_t count=read_u32(bytes+12U),expected=serialized_size(count);
 if(expected==0U||length!=expected||read_u32(bytes+length-4U)!=checksum(bytes,length-4U))return false;
 AccountDatabase candidate{};candidate.count=count;
 uint32_t cursor=kAccountStoreHeaderBytes;
 for(uint32_t i=0U;i<count;++i){
  StoredAccount& entry=candidate.accounts[i];AccountRecord& a=entry.account;
  a.id=read_u32(bytes+cursor);cursor+=4U;
  a.role=static_cast<Role>(bytes[cursor++]);a.enabled=bytes[cursor++];a.locked=bytes[cursor++];
  if(bytes[cursor++]!=0U)return false;
  a.reserved=0U;a.permissions=read_u32(bytes+cursor);cursor+=4U;
  for(uint32_t j=0U;j<32U;++j)a.username[j]=static_cast<char>(bytes[cursor++]);
  for(uint32_t j=0U;j<kVerifierBytes;++j)entry.verifier_phc[j]=static_cast<char>(bytes[cursor++]);
  if(!valid_stored_account(entry))return false;
  for(uint32_t j=0U;j<i;++j)
   if(candidate.accounts[j].account.id==a.id||
      find_by_username(&candidate.accounts[j].account,1U,a.username)!=nullptr)return false;
 }
 candidate.next_id=read_u32(bytes+cursor);
 if(candidate.next_id==0U)return false;
 for(uint32_t i=0U;i<count;++i)if(candidate.accounts[i].account.id>=candidate.next_id)return false;
 *output=candidate;return true;
}
}
#endif

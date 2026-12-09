#include "sosos/account_store.hpp"
#include <cstdlib>
#include <cstring>
#include <iostream>
namespace {
bool verifier_stub(void*,const uint8_t* password,uint32_t bytes,const char* phc,uint32_t phc_bytes) noexcept {
 return password!=nullptr&&bytes==2U&&password[0]=='p'&&password[1]=='w'&&
        phc!=nullptr&&phc_bytes>=48U;
}
}
int main(){
 using namespace sosos::identity;
 static constexpr char phc[]="$argon2id$v=19$m=24576,t=3,p=1$c2FsdHNhbHQ$YWJjZGVmZ2hpamtsbW5vcA";
 AccountRecord administrator{1U,Role::Administrator,1U,0U,0U,
  default_permissions(Role::Administrator),{'a','d','m','i','n',0}};
 AccountRecord standard{2U,Role::Standard,1U,0U,0U,
  default_permissions(Role::Standard),{'u','s','e','r',0}};
 AccountRecord locked_admin=administrator;locked_admin.locked=1U;
 if(!can_manage_accounts(administrator)||can_manage_accounts(standard)||
    can_manage_accounts(locked_admin))return 15;
 if(valid_new_password_length(7U)||!valid_new_password_length(8U)||
    !valid_new_password_length(128U)||valid_new_password_length(129U))return 20;
 if(!valid_initial_account_role(Role::Administrator)||
    valid_initial_account_role(Role::Standard)||
    valid_initial_account_role(Role::Guest))return 21;
 AccountDatabase first_run{};initialize(&first_run);
 StoredAccount factory_guest{};factory_guest.account={1U,Role::Guest,0U,0U,0U,
  default_permissions(Role::Guest),{'g','u','e','s','t',0}};
 if(!upsert(&first_run,factory_guest)||
    !initial_administrator_setup_available(first_run))return 17;
 StoredAccount first_user{};first_user.account={2U,Role::Standard,0U,0U,0U,
  default_permissions(Role::Standard),{'u','s','e','r',0}};
 if(!upsert(&first_run,first_user)||
    initial_administrator_setup_available(first_run))return 18;
 first_run.count=1U;
 first_run.accounts[0].account.enabled=1U;
 if(initial_administrator_setup_available(first_run))return 19;
 AccountDatabase database{};initialize(&database);
 StoredAccount alice{};alice.account={42U,Role::Standard,1U,0U,0U,
  default_permissions(Role::Standard),{'a','l','i','c','e',0}};
 for(uint32_t i=0U;i<sizeof(phc);++i)alice.verifier_phc[i]=phc[i];
 if(!valid_verifier_phc(alice.verifier_phc)||!valid_stored_account(alice))return 1;
 char invalid_phc[kVerifierBytes]="$argon2id$v=19$m=4096,t=3,p=1$c2FsdHNhbHQ$YWJjZGVmZ2hpamtsbW5vcA";
 if(valid_verifier_phc(invalid_phc))return 14;
 char oversized_phc[kVerifierBytes]="$argon2id$v=19$m=32768,t=3,p=1$c2FsdHNhbHQ$YWJjZGVmZ2hpamtsbW5vcA";
 if(valid_verifier_phc(oversized_phc))return 16;
 if(!upsert(&database,alice)||database.count!=1U||database.next_id!=43U)return 2;
 StoredAccount duplicate=alice;duplicate.account.id=43U;
 if(upsert(&database,duplicate)||database.count!=1U)return 3;
 uint8_t bytes[kAccountStoreMaxBytes]{};uint32_t written=0U;
 if(!encode(database,bytes,sizeof(bytes),&written)||written!=serialized_size(1U))return 4;
 AccountDatabase decoded{};if(!decode(bytes,written,&decoded)||decoded.count!=1U)return 5;
 const StoredAccount* found=find_username(decoded,"alice");
 if(found==nullptr||found->account.id!=42U||std::strcmp(found->verifier_phc,phc)!=0)return 6;
 const uint8_t password[2U]={'p','w'};AccountRecord authenticated{};
 if(!authenticate(decoded,"alice",password,sizeof(password),verifier_stub,nullptr,&authenticated)||
    authenticated.id!=42U)return 7;
 if(authenticate(decoded,"missing",password,sizeof(password),verifier_stub,nullptr,&authenticated))return 8;
 bytes[written/2U]^=0x40U;
 if(decode(bytes,written,&decoded))return 9;
 if(!remove_account(&database,42U)||database.count!=0U||remove_account(&database,42U))return 10;
 StoredAccount disabled{};disabled.account={7U,Role::Guest,0U,0U,0U,
  default_permissions(Role::Guest),{'g','u','e','s','t',0}};
 if(!upsert(&database,disabled))return 11;
 written=0U;if(!encode(database,bytes,sizeof(bytes),&written)||!decode(bytes,written,&decoded))return 12;
 if(authenticate(decoded,"guest",password,sizeof(password),verifier_stub,nullptr,&authenticated))return 13;
 std::cout<<"PASS: bounded persistent account database, corruption detection, uniqueness, and external credential verifier boundary\n";
 return EXIT_SUCCESS;
}

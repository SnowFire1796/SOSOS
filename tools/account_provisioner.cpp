#include "argon2.h"
#include "sosos/account_store.hpp"
#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <string>
#include <termios.h>
#include <unistd.h>

namespace {
bool read_password(std::string& password){
 termios old_state{};if(tcgetattr(STDIN_FILENO,&old_state)!=0)return false;
 termios hidden=old_state;hidden.c_lflag&=static_cast<tcflag_t>(~ECHO);
 if(tcsetattr(STDIN_FILENO,TCSAFLUSH,&hidden)!=0)return false;
 std::cerr<<"Password: ";std::getline(std::cin,password);
 (void)tcsetattr(STDIN_FILENO,TCSAFLUSH,&old_state);std::cerr<<"\n";
 return !password.empty()&&password.size()<=128U;
}
bool random_bytes(uint8_t* output,size_t count){
 std::ifstream source("/dev/urandom",std::ios::binary);
 if(!source)return false;source.read(reinterpret_cast<char*>(output),static_cast<std::streamsize>(count));
 return source.good()||source.gcount()==static_cast<std::streamsize>(count);
}
}
int main(int argc,char** argv){
 using namespace sosos::identity;
 if(argc!=4){std::cerr<<"Usage: account-provisioner <username> <admin|standard|guest> <ACCOUNTS.DB>\n";return 2;}
 if(!valid_username(argv[1])){std::cerr<<"Invalid username (lowercase ASCII, digits, dot, underscore, hyphen; max 31 chars).\n";return 2;}
 Role role=Role::Standard;
 const std::string role_text(argv[2]);
 if(role_text=="admin")role=Role::Administrator;else if(role_text=="guest")role=Role::Guest;
 else if(role_text!="standard"){std::cerr<<"Unknown role.\n";return 2;}
 std::string password;if(!read_password(password)){std::cerr<<"Password must contain 1–128 bytes.\n";return 2;}
 std::array<uint8_t,16U> salt{};if(!random_bytes(salt.data(),salt.size())){std::cerr<<"OS CSPRNG unavailable.\n";return 3;}
 std::array<char,128U> phc{};
 const int result=argon2id_hash_encoded(3U,65536U,1U,password.data(),password.size(),
  salt.data(),salt.size(),32U,phc.data(),phc.size());
 volatile char* wipe=password.data();for(size_t i=0U;i<password.size();++i)wipe[i]=0;
 if(result!=ARGON2_OK){std::cerr<<"Argon2id failed: "<<argon2_error_message(result)<<"\n";return 4;}
 AccountDatabase database{};initialize(&database);
 StoredAccount entry{};
 entry.account={1U,role,1U,0U,0U,default_permissions(role),{}};
 for(uint32_t i=0U;argv[1][i]!='\0'&&i<31U;++i)entry.account.username[i]=argv[1][i];
 for(uint32_t i=0U;i<phc.size();++i)entry.verifier_phc[i]=phc[i];
 if(!upsert(&database,entry)){std::cerr<<"Account record validation failed.\n";return 5;}
 std::array<uint8_t,kAccountStoreMaxBytes> encoded{};uint32_t written=0U;
 if(!encode(database,encoded.data(),encoded.size(),&written)){std::cerr<<"Account DB serialization failed.\n";return 6;}
 std::ofstream output(argv[3],std::ios::binary|std::ios::trunc);
 output.write(reinterpret_cast<const char*>(encoded.data()),static_cast<std::streamsize>(written));
 if(!output){std::cerr<<"Cannot write account database.\n";return 7;}
 std::cout<<"Provisioned "<<argv[1]<<" ("<<role_text<<") using Argon2id v=19, m=65536 KiB, t=3, p=1.\n";
 return 0;
}

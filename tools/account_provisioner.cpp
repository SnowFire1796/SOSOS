#include "argon2.h"
#include "sosos/account_store.hpp"
#include <array>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <string>
#include <termios.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {
bool read_hidden(std::string& password,const char* prompt){
 termios old_state{};if(tcgetattr(STDIN_FILENO,&old_state)!=0)return false;
 termios hidden=old_state;hidden.c_lflag&=static_cast<tcflag_t>(~ECHO);
 if(tcsetattr(STDIN_FILENO,TCSAFLUSH,&hidden)!=0)return false;
 std::cerr<<prompt;const bool read=static_cast<bool>(std::getline(std::cin,password));
 (void)tcsetattr(STDIN_FILENO,TCSAFLUSH,&old_state);std::cerr<<"\n";
 return read&&!password.empty()&&password.size()<=128U;
}
void wipe(std::string& value) noexcept{
 volatile char* bytes=value.data();for(size_t i=0U;i<value.size();++i)bytes[i]=0;
 value.clear();
}
bool constant_time_equal(const std::string& a,const std::string& b) noexcept{
 uint32_t difference=static_cast<uint32_t>(a.size()^b.size());
 for(size_t i=0U;i<128U;++i){
  const uint8_t left=i<a.size()?static_cast<uint8_t>(a[i]):0U;
  const uint8_t right=i<b.size()?static_cast<uint8_t>(b[i]):0U;
  difference|=static_cast<uint32_t>(left^right);
 }
 return difference==0U;
}
bool read_password(std::string& password){
 return read_hidden(password,"Password: ");
}
bool read_confirmed_password(std::string& password){
 std::string first,second;
 if(!read_hidden(first,"New password: ")||
    !read_hidden(second,"Confirm new password: ")){
  wipe(first);wipe(second);return false;
 }
 if(first.size()<sosos::identity::kMinimumPasswordBytes||
    first.size()>sosos::identity::kMaximumPasswordBytes){
  wipe(first);wipe(second);std::cerr<<"New passwords must contain 8–128 bytes.\n";return false;
 }
 if(!constant_time_equal(first,second)){
  wipe(first);wipe(second);std::cerr<<"Passwords do not match.\n";return false;
 }
 password.swap(first);wipe(first);wipe(second);return true;
}
bool random_bytes(uint8_t* output,size_t count){
 std::ifstream source("/dev/urandom",std::ios::binary);
 if(!source)return false;source.read(reinterpret_cast<char*>(output),static_cast<std::streamsize>(count));
 return source.good()||source.gcount()==static_cast<std::streamsize>(count);
}
bool make_verifier(const std::string& password,std::array<char,128U>& phc){
 if(password.size()<sosos::identity::kMinimumPasswordBytes||
    password.size()>sosos::identity::kMaximumPasswordBytes)return false;
 std::array<uint8_t,16U> salt{};
 if(!random_bytes(salt.data(),salt.size()))return false;
 const int result=argon2id_hash_encoded(3U,24576U,1U,password.data(),password.size(),
  salt.data(),salt.size(),32U,phc.data(),phc.size());
 if(result!=ARGON2_OK){
  std::cerr<<"Argon2id failed: "<<argon2_error_message(result)<<"\n";return false;
 }
 return true;
}
bool load_database(const char* path,sosos::identity::AccountDatabase& database){
 std::ifstream input(path,std::ios::binary|std::ios::ate);if(!input)return false;
 const std::streamoff length=input.tellg();
 if(length<0||length>static_cast<std::streamoff>(sosos::identity::kAccountStoreMaxBytes))return false;
 input.seekg(0,std::ios::beg);
 std::array<uint8_t,sosos::identity::kAccountStoreMaxBytes> bytes{};
 input.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(length));
 if(input.gcount()!=static_cast<std::streamsize>(length))return false;
 return sosos::identity::decode(bytes.data(),static_cast<uint32_t>(length),&database);
}
bool write_database_atomic(const char* path,const sosos::identity::AccountDatabase& database,
                           bool replace_existing){
 using namespace sosos::identity;
 std::array<uint8_t,kAccountStoreMaxBytes> encoded{};uint32_t written=0U;
 if(!encode(database,encoded.data(),encoded.size(),&written))return false;
 const std::string destination(path);
 const std::string temporary=destination+".tmp."+std::to_string(
  static_cast<unsigned long long>(getpid()));
 const int fd=open(temporary.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600);
 if(fd<0)return false;
 size_t offset=0U;bool okay=true;
 while(offset<written){
  const ssize_t count=write(fd,encoded.data()+offset,static_cast<size_t>(written)-offset);
  if(count<0&&errno==EINTR)continue;
  if(count<=0){okay=false;break;}
  offset+=static_cast<size_t>(count);
 }
 if(okay&&fsync(fd)!=0)okay=false;
 if(close(fd)!=0)okay=false;
 if(!okay){(void)unlink(temporary.c_str());return false;}
 if(replace_existing){
  if(rename(temporary.c_str(),destination.c_str())!=0){
   (void)unlink(temporary.c_str());return false;
  }
 }else{
  // link() is an atomic no-replace install: a concurrent or pre-existing
  // database can never be silently overwritten during first provisioning.
  if(link(temporary.c_str(),destination.c_str())!=0){
   (void)unlink(temporary.c_str());return false;
  }
  if(unlink(temporary.c_str())!=0)return false;
 }
 const size_t slash=destination.find_last_of('/');
 const std::string directory=slash==std::string::npos?".":(slash==0U?"/":destination.substr(0U,slash));
 const int directory_fd=open(directory.c_str(),O_RDONLY|O_DIRECTORY|O_CLOEXEC);
 if(directory_fd<0)return false;
 const bool synced=fsync(directory_fd)==0;
 const bool closed=close(directory_fd)==0;
 return synced&&closed;
}
int reset_account_password(const char* admin_name,const char* target_name,const char* path){
 using namespace sosos::identity;
 if(!valid_username(admin_name)||!valid_username(target_name)){
  std::cerr<<"Invalid username.\n";return 2;
 }
 AccountDatabase database{};
 if(!load_database(path,database)){std::cerr<<"Cannot read or validate account database.\n";return 3;}
 const StoredAccount* admin=find_username(database,admin_name);
 if(admin==nullptr||!can_manage_accounts(admin->account)){
  std::cerr<<"An enabled, unlocked administrator with ManageUsers is required.\n";return 4;
 }
 std::string admin_password;
 if(!read_password(admin_password)){wipe(admin_password);std::cerr<<"Invalid administrator password input.\n";return 4;}
 const int verified=argon2id_verify(admin->verifier_phc,admin_password.data(),admin_password.size());
 wipe(admin_password);
 if(verified!=ARGON2_OK){std::cerr<<"Administrator authentication failed.\n";return 4;}
 const StoredAccount* target=find_username(database,target_name);
 if(target==nullptr){std::cerr<<"Target account not found.\n";return 5;}
 std::string new_password;
 if(!read_confirmed_password(new_password)){wipe(new_password);std::cerr<<"Password reset cancelled.\n";return 6;}
 std::array<char,kVerifierBytes> phc{};
 const bool hashed=make_verifier(new_password,phc);wipe(new_password);
 if(!hashed){std::cerr<<"Could not create a new password verifier.\n";return 7;}
 StoredAccount updated=*target;
 for(uint32_t i=0U;i<phc.size();++i)updated.verifier_phc[i]=phc[i];
 updated.account.locked=0U;
 if(!upsert(&database,updated)){std::cerr<<"Updated account record failed validation.\n";return 8;}
 if(!write_database_atomic(path,database,true)){
  std::cerr<<"Could not atomically replace the account database.\n";return 9;
 }
 std::cout<<"Password reset for "<<target_name<<" using Argon2id; account lock cleared.\n";
 if(updated.account.enabled==0U)std::cout<<"Note: the account remains disabled.\n";
 return 0;
}
}
int main(int argc,char** argv){
 using namespace sosos::identity;
 if(argc==5&&std::string(argv[1])=="reset")
  return reset_account_password(argv[2],argv[3],argv[4]);
 if(argc!=4){
  std::cerr<<"Usage: account-provisioner <username> <admin|standard|guest> <ACCOUNTS.DB>\n"
           <<"   or: account-provisioner reset <admin-user> <target-user> <ACCOUNTS.DB>\n";
  return 2;
 }
 if(!valid_username(argv[1])){std::cerr<<"Invalid username (lowercase ASCII, digits, dot, underscore, hyphen; max 31 chars).\n";return 2;}
 Role role=Role::Standard;
 const std::string role_text(argv[2]);
 if(role_text=="admin")role=Role::Administrator;else if(role_text=="guest")role=Role::Guest;
 else if(role_text!="standard"){std::cerr<<"Unknown role.\n";return 2;}
 struct stat existing{};
 if(lstat(argv[3],&existing)==0){
  std::cerr<<"Account database already exists; refusing to overwrite it. Use the authenticated reset command.\n";return 6;
 }
 if(errno!=ENOENT){std::cerr<<"Cannot safely inspect the account database path.\n";return 6;}
 std::string password;
 if(!read_password(password)||password.size()<kMinimumPasswordBytes||
    password.size()>kMaximumPasswordBytes){
  wipe(password);std::cerr<<"Password must contain 8–128 bytes.\n";return 2;
 }
 std::array<char,128U> phc{};
 const bool hashed=make_verifier(password,phc);wipe(password);
 if(!hashed){std::cerr<<"Could not create password verifier.\n";return 4;}
 AccountDatabase database{};initialize(&database);
 StoredAccount entry{};
 entry.account={1U,role,1U,0U,0U,default_permissions(role),{}};
 for(uint32_t i=0U;argv[1][i]!='\0'&&i<31U;++i)entry.account.username[i]=argv[1][i];
 for(uint32_t i=0U;i<phc.size();++i)entry.verifier_phc[i]=phc[i];
 if(!upsert(&database,entry)){std::cerr<<"Account record validation failed.\n";return 5;}
 if(!write_database_atomic(argv[3],database,false)){std::cerr<<"Cannot atomically write account database.\n";return 7;}
 std::cout<<"Provisioned "<<argv[1]<<" ("<<role_text<<") using Argon2id v=19, m=24576 KiB, t=3, p=1.\n";
 return 0;
}

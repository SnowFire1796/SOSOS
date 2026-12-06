#include "sosos/argon2_verify.hpp"
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
static uint8_t scratch[24U*1024U*1024U];
int main(){
 using namespace sosos::identity;
 const char* phc="$argon2id$v=19$m=8192,t=2,p=1$c29tZXNhbHQ$pQ7IRfkMsUxGGo+RCyIPDLbbnN3T5YvcSjt8q11YDUI";
 const uint8_t password[]={'p','a','s','s','w','o','r','d'};
 if(!argon2id_verify_phc(password,sizeof(password),phc,{scratch,sizeof(scratch)}))return 1;
 const char* bootstrap_phc="$argon2id$v=19$m=24576,t=3,p=1$FaMRoJ8xChZ5zp7G8cAFjQ$njQO1kQVVVVIEkLXrHK7MQPK1JmSoX8EyHwMDLTHKpo";
 const uint8_t bootstrap_password[]={'6','6','6','1','1','8','1','7','9','6'};
 if(!argon2id_verify_phc(bootstrap_password,sizeof(bootstrap_password),bootstrap_phc,
                         {scratch,sizeof(scratch)}))return 9;
 const uint8_t wrong[]={'p','a','s','s','w','o','r','e'};
 if(argon2id_verify_phc(wrong,sizeof(wrong),phc,{scratch,sizeof(scratch)}))return 2;
 if(argon2id_verify_phc(password,sizeof(password),phc,{scratch,1024U}))return 3;
 for(uint8_t b:scratch)if(b!=0U)return 4;
 const uint8_t salt[16U]={0U,1U,2U,3U,4U,5U,6U,7U,8U,9U,10U,11U,12U,13U,14U,15U};
 char generated[128U]{};
 if(!argon2id_hash_phc(password,sizeof(password),salt,{scratch,sizeof(scratch)},
                       generated,sizeof(generated)))return 5;
 if(std::strstr(generated,"$argon2id$v=19$m=24576,t=3,p=1$")!=generated)return 6;
 if(!valid_verifier_phc(generated)||
    !argon2id_verify_phc(password,sizeof(password),generated,{scratch,sizeof(scratch)}))return 7;
 for(uint8_t b:scratch)if(b!=0U)return 8;
 std::cout<<"PASS: Argon2id v1.3 PHC verify/hash at 24 MiB, mismatch rejection, and scratch wiping\n";
 return EXIT_SUCCESS;
}

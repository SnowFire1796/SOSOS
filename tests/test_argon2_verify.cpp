#include "sosos/argon2_verify.hpp"
#include <cstdint>
#include <cstdlib>
#include <iostream>
static uint8_t scratch[8192U*1024U];
int main(){
 using namespace sosos::identity;
 const char* phc="$argon2id$v=19$m=8192,t=2,p=1$c29tZXNhbHQ$pQ7IRfkMsUxGGo+RCyIPDLbbnN3T5YvcSjt8q11YDUI";
 const uint8_t password[]={'p','a','s','s','w','o','r','d'};
 if(!argon2id_verify_phc(password,sizeof(password),phc,{scratch,sizeof(scratch)}))return 1;
 const uint8_t wrong[]={'p','a','s','s','w','o','r','e'};
 if(argon2id_verify_phc(wrong,sizeof(wrong),phc,{scratch,sizeof(scratch)}))return 2;
 if(argon2id_verify_phc(password,sizeof(password),phc,{scratch,1024U}))return 3;
 for(uint8_t b:scratch)if(b!=0U)return 4;
 std::cout<<"PASS: vetted Argon2id v1.3 PHC verification, mismatch rejection, and memory wiping\n";
 return EXIT_SUCCESS;
}

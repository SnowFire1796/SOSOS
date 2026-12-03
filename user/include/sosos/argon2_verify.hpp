#ifndef SOSOS_ARGON2_VERIFY_HPP
#define SOSOS_ARGON2_VERIFY_HPP
#include <stddef.h>
#include <stdint.h>
#include "argon2.h"
#include "sosos/account_store.hpp"

namespace sosos::identity {
struct Argon2Scratch { uint8_t* bytes;size_t capacity; };
inline Argon2Scratch g_argon2_scratch{};
inline int argon2_allocate(uint8_t** output,size_t bytes) noexcept {
 if(output==nullptr||g_argon2_scratch.bytes==nullptr||bytes>g_argon2_scratch.capacity)return ARGON2_MEMORY_ALLOCATION_ERROR;
 *output=g_argon2_scratch.bytes;return ARGON2_OK;
}
inline void argon2_release(uint8_t* memory,size_t bytes) noexcept {
 if(memory!=nullptr&&memory==g_argon2_scratch.bytes){
  volatile uint8_t* p=memory;for(size_t i=0U;i<bytes&&i<g_argon2_scratch.capacity;++i)p[i]=0U;
 }
}
inline int base64_value(char c) noexcept {
 if(c>='A'&&c<='Z')return c-'A';
 if(c>='a'&&c<='z')return c-'a'+26;
 if(c>='0'&&c<='9')return c-'0'+52;
 if(c=='+')return 62;if(c=='/')return 63;return -1;
}
inline bool decode_phc_base64(const char* input,uint32_t length,uint8_t* output,
                              uint32_t capacity,uint32_t* written) noexcept {
 if(input==nullptr||output==nullptr||written==nullptr)return false;
 uint32_t count=0U;uint32_t accumulator=0U;uint32_t bits=0U;
 for(uint32_t i=0U;i<length;++i){
  if(input[i]=='=')return false;
  const int value=base64_value(input[i]);if(value<0)return false;
  accumulator=(accumulator<<6U)|static_cast<uint32_t>(value);bits+=6U;
  if(bits>=8U){bits-=8U;if(count>=capacity)return false;output[count++]=static_cast<uint8_t>(accumulator>>bits);}
 }
 if(bits>=6U||(bits!=0U&&(accumulator&((1U<<bits)-1U))!=0U))return false;
 *written=count;return count!=0U;
}
inline bool parse_phc_costs(const char* phc,uint32_t* memory,uint32_t* iterations,
                            uint32_t* lanes,const char** salt,uint32_t* salt_length,
                            const char** hash,uint32_t* hash_length) noexcept {
 if(!valid_verifier_phc(phc)||memory==nullptr||iterations==nullptr||lanes==nullptr||
    salt==nullptr||salt_length==nullptr||hash==nullptr||hash_length==nullptr)return false;
 uint32_t i=17U; // Immediately after "$argon2id$v=19$m="
 auto number=[&](uint32_t* value) noexcept {
  uint32_t n=0U,digits=0U;
  while(phc[i]>='0'&&phc[i]<='9'){const uint32_t d=static_cast<uint32_t>(phc[i]-'0');
   if(n>(UINT32_MAX-d)/10U)return false;n=n*10U+d;++i;++digits;}
  if(digits==0U)return false;*value=n;return true;
 };
 if(!number(memory)||phc[i++]!=','||phc[i++]!='t'||phc[i++]!='='||
    !number(iterations)||phc[i++]!=','||phc[i++]!='p'||phc[i++]!='='||
    !number(lanes)||phc[i++]!='$')return false;
 const uint32_t salt_start=i;while(phc[i]!='\0'&&phc[i]!='$')++i;
 if(phc[i]!='$')return false;*salt=phc+salt_start;*salt_length=i-salt_start;
 const uint32_t hash_start=++i;while(phc[i]!='\0')++i;
 *hash=phc+hash_start;*hash_length=i-hash_start;
 return *memory>=8192U&&*memory<=65536U&&*iterations>=1U&&*iterations<=6U&&*lanes==1U&&
        *salt_length>=11U&&*salt_length<=64U&&*hash_length>=22U&&*hash_length<=86U&&\n        *lanes>=1U&&*lanes<=4U&&*memory>=8U*(*lanes);
}
inline bool argon2id_verify_phc(const uint8_t* password,uint32_t password_length,
                                const char* phc,Argon2Scratch scratch) noexcept {
 if(password==nullptr||password_length==0U||password_length>128U||scratch.bytes==nullptr)return false;
 uint32_t memory=0U,iterations=0U,lanes=0U,salt_chars=0U,hash_chars=0U;
 const char* salt_text=nullptr;const char* hash_text=nullptr;
 if(!parse_phc_costs(phc,&memory,&iterations,&lanes,&salt_text,&salt_chars,&hash_text,&hash_chars)||\n    scratch.capacity<static_cast<size_t>(memory)*1024U)return false;
 uint8_t salt_bytes[64U]{},expected[64U]{},actual[64U]{},password_copy[128U]{};
 uint32_t salt_size=0U,hash_size=0U;
 if(!decode_phc_base64(salt_text,salt_chars,salt_bytes,sizeof(salt_bytes),&salt_size)||
    !decode_phc_base64(hash_text,hash_chars,expected,sizeof(expected),&hash_size)||
    salt_size<8U||hash_size<16U)return false;
 for(uint32_t i=0U;i<password_length;++i)password_copy[i]=password[i];
 g_argon2_scratch=scratch;
 argon2_context context{};
 context.out=actual;context.outlen=hash_size;
 context.pwd=password_copy;context.pwdlen=password_length;
 context.salt=salt_bytes;context.saltlen=salt_size;
 context.t_cost=iterations;context.m_cost=memory;context.lanes=lanes;context.threads=1U;
 context.version=ARGON2_VERSION_13;context.allocate_cbk=argon2_allocate;context.free_cbk=argon2_release;
 context.flags=ARGON2_FLAG_CLEAR_PASSWORD;
 const int result=argon2_ctx(&context,Argon2_id);
 g_argon2_scratch={};
 volatile uint8_t* wipe=password_copy;for(uint32_t i=0U;i<sizeof(password_copy);++i)wipe[i]=0U;
 uint8_t difference=0U;
 if(result==ARGON2_OK)for(uint32_t i=0U;i<hash_size;++i)difference|=static_cast<uint8_t>(actual[i]^expected[i]);
 for(uint32_t i=0U;i<sizeof(salt_bytes);++i)salt_bytes[i]=0U;
 for(uint32_t i=0U;i<sizeof(expected);++i){expected[i]=0U;actual[i]=0U;}
 return result==ARGON2_OK&&difference==0U;
}
}
#endif

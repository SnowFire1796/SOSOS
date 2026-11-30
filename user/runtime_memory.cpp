#include <stdint.h>
extern "C" void* memset(void* destination,int value,unsigned long length) noexcept {
 auto* output=static_cast<uint8_t*>(destination);
 for(unsigned long i=0UL;i<length;++i)output[i]=static_cast<uint8_t>(value);
 return destination;
}
extern "C" void* memcpy(void* destination,const void* source,unsigned long length) noexcept {
 auto* output=static_cast<uint8_t*>(destination);const auto* input=static_cast<const uint8_t*>(source);
 for(unsigned long i=0UL;i<length;++i)output[i]=input[i];
 return destination;
}
extern "C" void* memmove(void* destination,const void* source,unsigned long length) noexcept {
 auto* output=static_cast<uint8_t*>(destination);const auto* input=static_cast<const uint8_t*>(source);
 const uintptr_t dst=reinterpret_cast<uintptr_t>(destination),src=reinterpret_cast<uintptr_t>(source);
 if(dst<src){for(unsigned long i=0UL;i<length;++i)output[i]=input[i];}
 else if(dst>src){for(unsigned long i=length;i!=0UL;--i)output[i-1UL]=input[i-1UL];}
 return destination;
}
extern "C" int memcmp(const void* left,const void* right,unsigned long length) noexcept {
 const auto* a=static_cast<const uint8_t*>(left);const auto* b=static_cast<const uint8_t*>(right);
 for(unsigned long i=0UL;i<length;++i)if(a[i]!=b[i])return a[i]<b[i]?-1:1;
 return 0;
}

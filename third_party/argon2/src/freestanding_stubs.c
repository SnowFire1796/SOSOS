#include <stddef.h>
#include "argon2.h"
#include "encoding.h"
/* The OS uses argon2_ctx with caller-owned memory and parses PHC strings in
 * its bounded account layer. Convenience encoded-string APIs are intentionally
 * unavailable in the freestanding build. */
int encode_string(char *dst,size_t dst_len,argon2_context *ctx,argon2_type type){
 (void)dst;(void)dst_len;(void)ctx;(void)type;return ARGON2_ENCODING_FAIL;
}
int decode_string(argon2_context *ctx,const char *str,argon2_type type){
 (void)ctx;(void)str;(void)type;return ARGON2_DECODING_FAIL;
}
size_t b64len(uint32_t len){(void)len;return 0U;}
size_t numlen(uint32_t num){(void)num;return 0U;}

/* Minimal freestanding C runtime primitives required by the upstream Argon2
 * verifier. Wiping uses volatile stores so the compiler cannot elide it. */
size_t strlen(const char* text){
 size_t length=0U;
 if(text==NULL)return 0U;
 while(text[length]!='\\0')++length;
 return length;
}
void explicit_bzero(void* memory,size_t bytes){
 volatile unsigned char* output=(volatile unsigned char*)memory;
 while(bytes!=0U){*output=0U;++output;--bytes;}
}

/* Convenience entry points are not used; allocations must flow through the
 * explicit caller-owned Argon2 memory callbacks. */
void *malloc(size_t size){(void)size;return NULL;}
void free(void *memory){(void)memory;}

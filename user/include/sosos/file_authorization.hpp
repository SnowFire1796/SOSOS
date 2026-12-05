#ifndef SOSOS_FILE_AUTHORIZATION_HPP
#define SOSOS_FILE_AUTHORIZATION_HPP
#include <stdint.h>

namespace sosos::service::filesystem {
inline constexpr uint32_t kCanonicalPathBytes=24U;

// The filesystem IPC protocol stores paths in fixed-size, NUL-terminated
// fields. Always bound the scan by that field size before comparing names.
inline bool is_account_database_path(const char* path,uint32_t capacity) noexcept {
    static constexpr char expected[]="ACCOUNTS.DB";
    if(path==nullptr||capacity==0U)return false;
    uint32_t length=0U;
    while(length<capacity&&path[length]!='\0')++length;
    if(length==capacity||length==0U)return false;

    // Authorization must compare the canonical target, not a raw path spelling.
    uint32_t starts[24U]{};
    uint32_t sizes[24U]{};
    uint32_t count=0U;
    uint32_t cursor=0U;
    while(cursor<length){
        while(cursor<length&&path[cursor]=='/')++cursor;
        if(cursor==length)break;
        const uint32_t start=cursor;
        while(cursor<length&&path[cursor]!='/')++cursor;
        const uint32_t bytes=cursor-start;
        if(bytes==1U&&path[start]=='.')continue;
        if(bytes==2U&&path[start]=='.'&&path[start+1U]=='.'){
            if(count!=0U)--count;
            continue;
        }
        if(count>=24U)return false;
        starts[count]=start;sizes[count]=bytes;++count;
    }
    constexpr uint32_t expected_bytes=static_cast<uint32_t>(sizeof(expected)-1U);
    if(count!=1U||sizes[0]!=expected_bytes)return false;
    for(uint32_t i=0U;i<expected_bytes;++i){
        char value=path[starts[0]+i];
        if(value>='a'&&value<='z')value=static_cast<char>(value-'a'+'A');
        if(value!=expected[i])return false;
    }
    return true;
}
}
#endif

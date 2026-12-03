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
    while(length<capacity&&path[length]!='\\0')++length;
    if(length==capacity)return false;

    uint32_t cursor=0U;
    while(cursor<length&&path[cursor]=='/')++cursor;
    constexpr uint32_t expected_bytes=static_cast<uint32_t>(sizeof(expected)-1U);
    if(length-cursor<expected_bytes)return false;
    for(uint32_t i=0U;i<expected_bytes;++i){
        char value=path[cursor+i];
        if(value>='a'&&value<='z')value=static_cast<char>(value-'a'+'A');
        if(value!=expected[i])return false;
    }
    cursor+=expected_bytes;
    while(cursor<length&&path[cursor]=='/')++cursor;
    return cursor==length;
}
}
#endif

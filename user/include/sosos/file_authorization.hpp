#ifndef SOSOS_FILE_AUTHORIZATION_HPP
#define SOSOS_FILE_AUTHORIZATION_HPP
#include <stdint.h>
namespace sosos::service::filesystem {
inline constexpr uint32_t kCanonicalPathBytes=24U;
inline bool is_root_file_path(const char* path,uint32_t capacity,
                              const char* expected,uint32_t expected_bytes) noexcept {
    if(path==nullptr||capacity==0U||expected==nullptr||expected_bytes==0U)return false;
    uint32_t length=0U;
    while(length<capacity&&path[length]!='\0')++length;
    if(length==capacity||length==0U)return false;
    uint32_t starts[24U]{},sizes[24U]{},count=0U,cursor=0U;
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
    if(count!=1U||sizes[0]!=expected_bytes)return false;
    for(uint32_t i=0U;i<expected_bytes;++i){
        char value=path[starts[0]+i];
        if(value>='a'&&value<='z')value=static_cast<char>(value-'a'+'A');
        if(value!=expected[i])return false;
    }
    return true;
}
inline bool is_temporary_path(const char* path,uint32_t capacity) noexcept {
    if(path==nullptr||capacity==0U||path[0]!='/')return false;
    uint32_t length=0U;while(length<capacity&&path[length]!='\\0')++length;
    if(length==capacity||length==0U)return false;
    uint32_t starts[24U]{},sizes[24U]{},count=0U,cursor=0U;
    while(cursor<length){
        while(cursor<length&&path[cursor]=='/')++cursor;
        if(cursor==length)break;
        const uint32_t start=cursor;
        while(cursor<length&&path[cursor]!='/')++cursor;
        const uint32_t bytes=cursor-start;
        if(bytes==1U&&path[start]=='.')continue;
        if(bytes==2U&&path[start]=='.'&&path[start+1U]=='.'){
            if(count==0U)return false;
            --count;continue;
        }
        if(count>=24U)return false;
        starts[count]=start;sizes[count]=bytes;++count;
    }
    return count>=2U&&sizes[0]==3U&&path[starts[0]]=='t'&&
           path[starts[0]+1U]=='m'&&path[starts[0]+2U]=='p';
}
inline bool is_account_database_path(const char* path,uint32_t capacity) noexcept {
    return is_root_file_path(path,capacity,"ACCOUNTS.DB",11U);
}
inline bool is_protected_system_path(const char* path,uint32_t capacity) noexcept {
    return is_root_file_path(path,capacity,"INIT.SOS",8U)||
           is_root_file_path(path,capacity,"CONSOLE.SOS",11U)||
           is_root_file_path(path,capacity,"FILESYS.SOS",11U)||
           is_root_file_path(path,capacity,"SAMPLE.SOS",10U)||
           is_root_file_path(path,capacity,"WINMGR.SOS",10U)||
           is_root_file_path(path,capacity,"WM1.JRN",7U)||
           is_root_file_path(path,capacity,"WM2.JRN",7U)||
           is_root_file_path(path,capacity,"WM3.JRN",7U)||
           is_root_file_path(path,capacity,"WM4.JRN",7U);
}
}
#endif

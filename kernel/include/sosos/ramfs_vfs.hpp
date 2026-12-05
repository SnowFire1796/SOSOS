#ifndef SOSOS_RAMFS_VFS_HPP
#define SOSOS_RAMFS_VFS_HPP
#include "sosos/ramfs.hpp"
#include "sosos/vfs.hpp"
namespace sosos::storage {
template<uint32_t Nodes,uint32_t FileBytes,uint32_t NameBytes>
bool ramfs_stat(void* context,const char* path,FileInfo* out) noexcept {
 if(context==nullptr||out==nullptr)return false;using Fs=RamFs<Nodes,FileBytes,NameBytes>;typename Fs::Entry entry;
 if(static_cast<Fs*>(context)->stat(path,&entry)!=FsError::None)return false;
 out->type=static_cast<uint32_t>(entry.type);out->size=entry.size;out->opaque=entry.handle;return true;
}
template<uint32_t Nodes,uint32_t FileBytes,uint32_t NameBytes>
bool ramfs_read(void* context,const char* path,uint32_t offset,void* output,uint32_t capacity,uint32_t* bytes) noexcept {
 return context!=nullptr&&static_cast<RamFs<Nodes,FileBytes,NameBytes>*>(context)->read_file(path,offset,output,capacity,bytes)==FsError::None;
}
template<uint32_t Nodes,uint32_t FileBytes,uint32_t NameBytes>
bool ramfs_write(void* context,const char* path,uint32_t offset,const void* input,uint32_t bytes) noexcept {
 return context!=nullptr&&static_cast<RamFs<Nodes,FileBytes,NameBytes>*>(context)->write_file(path,offset,input,bytes)==FsError::None;
}
template<uint32_t Nodes,uint32_t FileBytes,uint32_t NameBytes>
bool ramfs_list(void* context,const char* path,uint32_t index,char* name,uint32_t capacity,FileInfo* out) noexcept {
 if(context==nullptr||name==nullptr||out==nullptr)return false;using Fs=RamFs<Nodes,FileBytes,NameBytes>;typename Fs::Entry entry{};
 if(static_cast<Fs*>(context)->list(path,index,&entry)!=FsError::None)return false;
 uint32_t n=0U;while(entry.name[n]!='\0')++n;if(n+1U>capacity)return false;
 for(uint32_t i=0;i<=n;++i)name[i]=entry.name[i];out->type=static_cast<uint32_t>(entry.type);out->size=entry.size;out->opaque=entry.handle;return true;
}
template<uint32_t Nodes,uint32_t FileBytes,uint32_t NameBytes>
bool ramfs_create(void* context,const char* path,uint32_t type) noexcept {
 if(context==nullptr||type>1U)return false;auto& fs=*static_cast<RamFs<Nodes,FileBytes,NameBytes>*>(context);
 return (type==0U?fs.mkdir(path):fs.create_file(path))==FsError::None;
}
template<uint32_t Nodes,uint32_t FileBytes,uint32_t NameBytes>
bool ramfs_remove(void* context,const char* path) noexcept {
 return context!=nullptr&&static_cast<RamFs<Nodes,FileBytes,NameBytes>*>(context)->unlink(path)==FsError::None;
}
template<uint32_t Nodes,uint32_t FileBytes,uint32_t NameBytes>
FileSystemOps ramfs_operations() noexcept {
 return {ramfs_stat<Nodes,FileBytes,NameBytes>,ramfs_read<Nodes,FileBytes,NameBytes>,
         ramfs_write<Nodes,FileBytes,NameBytes>,ramfs_list<Nodes,FileBytes,NameBytes>,
         ramfs_create<Nodes,FileBytes,NameBytes>,ramfs_remove<Nodes,FileBytes,NameBytes>,nullptr};
}
}
#endif

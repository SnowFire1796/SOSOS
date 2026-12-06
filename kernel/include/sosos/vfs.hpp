#ifndef SOSOS_VFS_HPP
#define SOSOS_VFS_HPP
#include <stdint.h>
namespace sosos::storage {
inline constexpr uint32_t kVfsMountCapacity=8U,kVfsPathBytes=128U;
enum class FileType:uint32_t { Directory=1U,File=2U };
enum FileAccess:uint8_t { ReadAccess=1U,WriteAccess=2U };
using FileHandle=uint32_t;
struct FileInfo { uint32_t type;uint32_t size;uint64_t opaque; };
struct FileSystemOps {
 bool(*stat)(void*,const char*,FileInfo*) noexcept;
 bool(*read)(void*,const char*,uint32_t,void*,uint32_t,uint32_t*) noexcept;
 bool(*write)(void*,const char*,uint32_t,const void*,uint32_t) noexcept;
 bool(*list)(void*,const char*,uint32_t,char*,uint32_t,FileInfo*) noexcept;
 bool(*create)(void*,const char*,uint32_t) noexcept;
 bool(*remove)(void*,const char*) noexcept;
 bool(*replace)(void*,const char*,const void*,uint32_t) noexcept;
};
struct Mount { bool used;uint16_t generation;char prefix[kVfsPathBytes];void* context;FileSystemOps ops; };
class Vfs {
public:
 explicit Vfs(uint16_t generation_seed=1U) noexcept { if(generation_seed==0U)generation_seed=1U;for(auto& m:mounts_){m.used=false;m.generation=generation_seed;m.prefix[0]='\0';m.context=nullptr;m.ops.stat=nullptr;m.ops.read=nullptr;m.ops.write=nullptr;m.ops.list=nullptr;m.ops.create=nullptr;m.ops.remove=nullptr;m.ops.replace=nullptr;}for(auto& f:files_){f.used=false;f.generation=generation_seed;f.mount_index=0U;f.access=0U;f.path[0]='\0';} }
 bool mount(const char* prefix,void* context,const FileSystemOps& ops) noexcept {
  if(prefix==nullptr||prefix[0]!='/'||context==nullptr||ops.stat==nullptr||ops.read==nullptr)return false;
  uint32_t n=0U;while(prefix[n]!='\0'){if(n>=kVfsPathBytes-1U)return false;++n;}
  if(n>1U&&prefix[n-1U]=='/')return false;
  for(const auto& m:mounts_)if(m.used&&equal(m.prefix,prefix))return false;
  for(auto& m:mounts_)if(!m.used){m.used=true;m.context=context;m.ops=ops;for(uint32_t i=0;i<=n;++i)m.prefix[i]=prefix[i];return true;}return false;
 }
 bool unmount(const char* prefix) noexcept {if(prefix==nullptr)return false;for(uint32_t i=0U;i<kVfsMountCapacity;++i)if(mounts_[i].used&&equal(mounts_[i].prefix,prefix)){for(const auto& f:files_)if(f.used&&f.mount_index==i)return false;auto& m=mounts_[i];m.used=false;m.context=nullptr;m.ops={};m.prefix[0]='\0';++m.generation;if(m.generation==0U)m.generation=1U;return true;}return false;}
 bool stat(const char* path,FileInfo* out) const noexcept {if(out==nullptr)return false;const Mount* m=resolve(path);const char* rel=nullptr;return m!=nullptr&&relative(*m,path,&rel)&&m->ops.stat(m->context,rel,out);}
 bool read(const char* path,uint32_t off,void* out,uint32_t cap,uint32_t* n) const noexcept {if(n==nullptr||(cap!=0U&&out==nullptr))return false;const Mount* m=resolve(path);const char* rel=nullptr;return m!=nullptr&&relative(*m,path,&rel)&&m->ops.read(m->context,rel,off,out,cap,n);}
 bool write(const char* path,uint32_t off,const void* data,uint32_t n) const noexcept {if(n!=0U&&data==nullptr)return false;const Mount* m=resolve(path);const char* rel=nullptr;return m!=nullptr&&relative(*m,path,&rel)&&m->ops.write!=nullptr&&m->ops.write(m->context,rel,off,data,n);}
 bool list(const char* path,uint32_t index,char* name,uint32_t cap,FileInfo* info) const noexcept {if(name==nullptr||cap==0U||info==nullptr)return false;const Mount* m=resolve(path);const char* rel=nullptr;return m!=nullptr&&relative(*m,path,&rel)&&m->ops.list!=nullptr&&m->ops.list(m->context,rel,index,name,cap,info);}
 bool create(const char* path,uint32_t type) const noexcept {const Mount* m=resolve(path);const char* rel=nullptr;return m!=nullptr&&relative(*m,path,&rel)&&m->ops.create!=nullptr&&m->ops.create(m->context,rel,type);}
 bool remove(const char* path) const noexcept {const Mount* m=resolve(path);const char* rel=nullptr;return m!=nullptr&&relative(*m,path,&rel)&&m->ops.remove!=nullptr&&m->ops.remove(m->context,rel);}
 bool replace(const char* path,const void* data,uint32_t bytes) const noexcept {if(bytes!=0U&&data==nullptr)return false;const Mount* m=resolve(path);const char* rel=nullptr;return m!=nullptr&&relative(*m,path,&rel)&&m->ops.replace!=nullptr&&m->ops.replace(m->context,rel,data,bytes);}
 FileHandle open(const char* path,uint8_t access) noexcept {
  if(access==0U||(access&static_cast<uint8_t>(~(ReadAccess|WriteAccess)))!=0U)return 0U;
  const Mount* m=resolve(path);const char* rel=nullptr;FileInfo info;
  if(m==nullptr||!relative(*m,path,&rel)||!m->ops.stat(m->context,rel,&info)||info.type!=static_cast<uint32_t>(FileType::File))return 0U;
  const uint32_t mount_index=static_cast<uint32_t>(m-mounts_);
  if((access&ReadAccess)!=0U&&m->ops.read==nullptr)return 0U;
  if((access&WriteAccess)!=0U&&m->ops.write==nullptr)return 0U;
  for(uint32_t i=0U;i<kVfsMountCapacity*2U;++i)if(!files_[i].used){
   FileSlot& f=files_[i];f.used=true;f.mount_index=static_cast<uint8_t>(mount_index);f.access=access;
   uint32_t n=0U;while(rel[n]!='\0'&&n<kVfsPathBytes-1U){f.path[n]=rel[n];++n;}if(rel[n]!='\0'){f.used=false;return 0U;}f.path[n]='\0';
   return (static_cast<uint32_t>(f.generation)<<16U)|(i+1U);
  }
  return 0U;
 }
 bool close(FileHandle handle) noexcept {FileSlot* f=nullptr;if(!decode(handle,nullptr,&f))return false;f->used=false;f->path[0]='\0';++f->generation;if(f->generation==0U)f->generation=1U;return true;}
 bool read(FileHandle handle,uint32_t offset,void* output,uint32_t capacity,uint32_t* bytes) const noexcept {
  if(bytes==nullptr||(capacity!=0U&&output==nullptr))return false;
  const FileSlot* f=nullptr;if(!decode_const(handle,&f)||(f->access&ReadAccess)==0U||f->mount_index>=kVfsMountCapacity)return false;
  const Mount& m=mounts_[f->mount_index];return m.used&&m.ops.read!=nullptr&&m.ops.read(m.context,f->path,offset,output,capacity,bytes);
 }
 bool write(FileHandle handle,uint32_t offset,const void* input,uint32_t bytes) const noexcept {
  if(bytes!=0U&&input==nullptr)return false;
  const FileSlot* f=nullptr;if(!decode_const(handle,&f)||(f->access&WriteAccess)==0U||f->mount_index>=kVfsMountCapacity)return false;
  const Mount& m=mounts_[f->mount_index];return m.used&&m.ops.write!=nullptr&&m.ops.write(m.context,f->path,offset,input,bytes);
 }
 uint32_t mount_count() const noexcept {uint32_t n=0U;for(const auto& m:mounts_)if(m.used)++n;return n;}
private:
 struct FileSlot { bool used;uint16_t generation;uint8_t mount_index;uint8_t access;char path[kVfsPathBytes]; };
 Mount mounts_[kVfsMountCapacity];
 FileSlot files_[kVfsMountCapacity*2U];
 bool decode(FileHandle handle,uint32_t* index,FileSlot** out) noexcept {const uint32_t slot=handle&0xFFFFU;const uint32_t generation=handle>>16U;if(slot==0U||slot>kVfsMountCapacity*2U||generation==0U)return false;FileSlot& f=files_[slot-1U];if(!f.used||f.generation!=generation)return false;if(index!=nullptr)*index=slot-1U;if(out!=nullptr)*out=&f;return true;}
 bool decode_const(FileHandle handle,const FileSlot** out) const noexcept {const uint32_t slot=handle&0xFFFFU;const uint32_t generation=handle>>16U;if(slot==0U||slot>kVfsMountCapacity*2U||generation==0U)return false;const FileSlot& f=files_[slot-1U];if(!f.used||f.generation!=generation)return false;if(out!=nullptr)*out=&f;return true;}
 static bool equal(const char* a,const char* b) noexcept {uint32_t i=0;while(a[i]!='\0'&&b[i]!='\0'){if(a[i]!=b[i])return false;++i;}return a[i]==b[i];}
 static bool prefix_match(const char* prefix,const char* path) noexcept {uint32_t i=0;while(prefix[i]!='\0'){if(path[i]!=prefix[i])return false;++i;}return i==1U||path[i]=='\0'||path[i]=='/';}
 static bool relative(const Mount& m,const char* path,const char** out) noexcept {if(path==nullptr||out==nullptr||path[0]!='/')return false;uint32_t n=0;while(m.prefix[n]!='\0')++n;if(!prefix_match(m.prefix,path))return false;*out=(n==1U&&m.prefix[0]=='/')?path:path+n;if(**out=='\0')*out="/";return true;}
 static bool valid_path(const char* path) noexcept {if(path==nullptr||path[0]!='/')return false;for(uint32_t i=0U;i<kVfsPathBytes;++i)if(path[i]=='\0')return true;return false;}
 const Mount* resolve(const char* path) const noexcept {if(!valid_path(path))return nullptr;const Mount* best=nullptr;uint32_t best_len=0U;for(const auto& m:mounts_)if(m.used&&prefix_match(m.prefix,path)){uint32_t n=0;while(m.prefix[n]!='\0')++n;if(n>best_len){best=&m;best_len=n;}}return best;}
};
}
#endif

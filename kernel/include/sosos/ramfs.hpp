#ifndef SOSOS_RAMFS_HPP
#define SOSOS_RAMFS_HPP
#include <stdint.h>
namespace sosos::storage {
enum class NodeType:uint8_t { Free,Directory,File };
enum class FsError:uint8_t { None,InvalidPath,NotFound,Exists,NotDirectory,IsDirectory,NoSpace,TooLarge,NotEmpty,InvalidHandle };
template<uint32_t NodeCapacity,uint32_t FileCapacity,uint32_t NameCapacity=31U>
class RamFs {
 static_assert(NodeCapacity>=2U&&NodeCapacity<=65535U&&FileCapacity>0U&&FileCapacity<=65535U&&NameCapacity>=1U);
 struct Node { NodeType type;uint16_t parent;uint16_t generation;uint16_t size;char name[NameCapacity+1U];uint8_t data[FileCapacity]; };
public:
 using Handle=uint32_t;
 struct Entry { Handle handle;NodeType type;uint32_t size;char name[NameCapacity+1U]; };
 RamFs() noexcept { for(uint32_t i=0;i<NodeCapacity;++i)clear(nodes_[i]);nodes_[0].type=NodeType::Directory;nodes_[0].generation=1U;nodes_[0].parent=0U; }
 Handle root() const noexcept { return make_handle(0U); }
 bool valid_handle(Handle handle) const noexcept { const uint32_t slot=handle&0xFFFFU;if(slot==0U||slot>NodeCapacity)return false;const Node& n=nodes_[slot-1U];return n.type!=NodeType::Free&&static_cast<uint16_t>(handle>>16U)==n.generation; }
 bool valid_handle(Handle handle) const noexcept { const uint32_t slot=(handle&0xFFFFU);if(slot==0U||slot>NodeCapacity)return false;const Node& n=nodes_[slot-1U];return n.type!=NodeType::Free&&static_cast<uint16_t>(handle>>16U)==n.generation; }
 FsError mkdir(const char* path) noexcept { return create(path,NodeType::Directory); }
 FsError create_file(const char* path) noexcept { return create(path,NodeType::File); }
 FsError write_file(const char* path,uint32_t offset,const void* data,uint32_t length) noexcept {
  if(data==nullptr&&length!=0U)return FsError::InvalidPath;
  const int index=resolve(path);if(index<0)return last_error_;
  Node& n=nodes_[static_cast<uint32_t>(index)];if(n.type==NodeType::Directory)return FsError::IsDirectory;
  if(offset>FileCapacity||length>FileCapacity-offset)return FsError::TooLarge;
  const auto* src=static_cast<const uint8_t*>(data);for(uint32_t i=0;i<length;++i)n.data[offset+i]=src[i];
  const uint32_t end=offset+length;if(end>n.size)n.size=static_cast<uint16_t>(end);return FsError::None;
 }
 FsError read_file(const char* path,uint32_t offset,void* output,uint32_t capacity,uint32_t* read_bytes) const noexcept {
  if(output==nullptr||read_bytes==nullptr)return FsError::InvalidPath;
  const int index=resolve_const(path);if(index<0)return last_error_;
  const Node& n=nodes_[static_cast<uint32_t>(index)];if(n.type==NodeType::Directory)return FsError::IsDirectory;
  if(offset>n.size)return FsError::InvalidPath;
  const uint32_t count=(n.size-offset)<capacity?(n.size-offset):capacity;
  auto* dst=static_cast<uint8_t*>(output);for(uint32_t i=0;i<count;++i)dst[i]=n.data[offset+i];*read_bytes=count;return FsError::None;
 }
 FsError stat(const char* path,Entry* out) const noexcept {
  if(out==nullptr)return FsError::InvalidHandle;const int index=resolve_const(path);if(index<0)return last_error_;
  const Node& n=nodes_[static_cast<uint32_t>(index)];out->handle=make_handle(static_cast<uint32_t>(index));out->type=n.type;out->size=n.size;
  for(uint32_t i=0;i<=NameCapacity;++i)out->name[i]=n.name[i];return FsError::None;
 }
 FsError list(const char* path,uint32_t ordinal,Entry* out) const noexcept {
  if(out==nullptr)return FsError::InvalidHandle;const int parent=resolve_const(path);if(parent<0)return last_error_;
  if(nodes_[static_cast<uint32_t>(parent)].type!=NodeType::Directory)return FsError::NotDirectory;
  for(uint32_t i=1;i<NodeCapacity;++i)if(nodes_[i].type!=NodeType::Free&&nodes_[i].parent==static_cast<uint16_t>(parent)){
   if(ordinal--==0U){const Node& n=nodes_[i];out->handle=make_handle(i);out->type=n.type;out->size=n.size;for(uint32_t j=0;j<=NameCapacity;++j)out->name[j]=n.name[j];return FsError::None;}
  }
  return FsError::NotFound;
 }
 FsError unlink(const char* path) noexcept {
  const int index=resolve(path);if(index<=0)return index==0?FsError::InvalidPath:last_error_;
  Node& n=nodes_[static_cast<uint32_t>(index)];
  if(n.type==NodeType::Directory)for(uint32_t i=1;i<NodeCapacity;++i)if(nodes_[i].type!=NodeType::Free&&nodes_[i].parent==static_cast<uint16_t>(index))return FsError::NotEmpty;
  const uint16_t generation=static_cast<uint16_t>(n.generation+1U);clear(n);n.generation=generation==0U?1U:generation;return FsError::None;
 }
 uint32_t used_nodes() const noexcept { uint32_t n=0;for(const Node& x:nodes_)if(x.type!=NodeType::Free)++n;return n; }
private:
 Node nodes_[NodeCapacity]{};mutable FsError last_error_=FsError::None;
 static void clear(Node& n) noexcept { n.type=NodeType::Free;n.parent=0U;n.size=0U;if(n.generation==0U)n.generation=1U;for(uint32_t i=0;i<=NameCapacity;++i)n.name[i]='\0';for(uint32_t i=0;i<FileCapacity;++i)n.data[i]=0U; }
 Handle make_handle(uint32_t i) const noexcept { return (static_cast<uint32_t>(nodes_[i].generation)<<16U)|(i+1U); }
 static bool equal(const char* a,const char* b,uint32_t length) noexcept { for(uint32_t i=0;i<length;++i)if(a[i]!=b[i])return false;return true; }
 int find_child(uint32_t parent,const char* name,uint32_t length) const noexcept {
  for(uint32_t i=1;i<NodeCapacity;++i){const Node& n=nodes_[i];if(n.type==NodeType::Free||n.parent!=parent)continue;uint32_t j=0;while(j<=NameCapacity&&n.name[j]!='\0')++j;if(j==length&&equal(n.name,name,length))return static_cast<int>(i);}return -1;
 }
 int resolve_impl(const char* path) const noexcept {
  if(path==nullptr||path[0]!='/'){last_error_=FsError::InvalidPath;return -1;}
  uint32_t pos=1U,current=0U;
  while(path[pos]!='\0'){
   while(path[pos]=='/')++pos;if(path[pos]=='\0')break;
   const uint32_t begin=pos;while(path[pos]!='\0'&&path[pos]!='/')++pos;const uint32_t len=pos-begin;
   if(nodes_[current].type!=NodeType::Directory){last_error_=FsError::NotDirectory;return -1;}
   if(nodes_[current].type!=NodeType::Directory){last_error_=FsError::NotDirectory;return -1;}
   if(len==1U&&path[begin]=='.')continue;
   if(len==2U&&path[begin]=='.'&&path[begin+1U]=='.'){if(current!=0U)current=nodes_[current].parent;continue;}
   if(len==0U||len>NameCapacity){last_error_=FsError::InvalidPath;return -1;}
   const int child=find_child(current,path+begin,len);if(child<0){last_error_=FsError::NotFound;return -1;}current=static_cast<uint32_t>(child);
  }
  last_error_=FsError::None;return static_cast<int>(current);
 }
 int resolve(const char* p) const noexcept { return resolve_impl(p); }
 int resolve_const(const char* p) const noexcept { return resolve_impl(p); }
 FsError create(const char* path,NodeType type) noexcept {
  if(path==nullptr||path[0]!='/'||path[1]=='\0')return FsError::InvalidPath;
  uint32_t end=0;while(path[end]!='\0')++end;while(end>1U&&path[end-1U]=='/')--end;
  uint32_t split=end;while(split>1U&&path[split-1U]!='/')--split;
  const uint32_t name_len=end-split;if(name_len==0U||name_len>NameCapacity)return FsError::InvalidPath;
  char parent_path[256];if(split==1U){parent_path[0]='/';parent_path[1]='\0';}
  else {uint32_t n=split-1U;if(n>=sizeof(parent_path))return FsError::InvalidPath;for(uint32_t i=0;i<n;++i)parent_path[i]=path[i];parent_path[n]='\0';}
  const int parent=resolve(parent_path);if(parent<0)return last_error_;if(nodes_[static_cast<uint32_t>(parent)].type!=NodeType::Directory)return FsError::NotDirectory;
  if(find_child(static_cast<uint32_t>(parent),path+split,name_len)>=0)return FsError::Exists;
  for(uint32_t i=1;i<NodeCapacity;++i)if(nodes_[i].type==NodeType::Free){Node& n=nodes_[i];clear(n);n.type=type;n.parent=static_cast<uint16_t>(parent);for(uint32_t j=0;j<name_len;++j)n.name[j]=path[split+j];n.name[name_len]='\0';return FsError::None;}
  return FsError::NoSpace;
 }
};
}
#endif

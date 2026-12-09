#include "sosos/fat32.hpp"
#include <cassert>
#include <cstdint>
static constexpr uint32_t kSectors=70000U;
static uint8_t disk[kSectors*512U];
static bool fail_next_read=false;static uint64_t fail_read_lba=UINT64_MAX;
static bool read_disk(void*,uint64_t lba,uint32_t count,void* out) noexcept {
 if(lba>=kSectors||count>kSectors-lba)return false;
 if(fail_next_read&&fail_read_lba>=lba&&fail_read_lba<lba+count){fail_next_read=false;return false;}
 auto* d=static_cast<uint8_t*>(out);for(uint32_t i=0;i<count*512U;++i)d[i]=disk[lba*512U+i];return true;
}
static uint32_t flush_count=0U;
static bool fail_next_flush=false;
static uint64_t watched_directory_lba=UINT64_MAX;
static uint32_t flushes_at_directory_write=0U;
static bool watch_directory_write=false;
static bool flush_disk(void*) noexcept {++flush_count;if(fail_next_flush){fail_next_flush=false;return false;}return true;}
static bool write_disk(void*,uint64_t lba,uint32_t count,const void* in) noexcept {
 if(lba>=kSectors||count>kSectors-lba)return false;
 if(watch_directory_write&&lba<=watched_directory_lba&&
    watched_directory_lba<lba+count){
  flushes_at_directory_write=flush_count;
  watch_directory_write=false;
 }
 const auto* s=static_cast<const uint8_t*>(in);
 for(uint32_t i=0;i<count*512U;++i)disk[lba*512U+i]=s[i];
 return true;
}
static void put16(uint8_t* p,uint16_t v){p[0]=static_cast<uint8_t>(v);p[1]=static_cast<uint8_t>(v>>8U);}
static void put32(uint8_t* p,uint32_t v){put16(p,static_cast<uint16_t>(v));put16(p+2U,static_cast<uint16_t>(v>>16U));}
int main(){
 disk[510]=0x55U;disk[511]=0xAAU;put16(disk+11U,512U);disk[13]=1U;put16(disk+14U,32U);disk[16]=2U;put32(disk+32U,kSectors);put32(disk+36U,600U);put32(disk+44U,2U);
 put32(disk+32U*512U+8U,0x0FFFFFFFU);put32(disk+32U*512U+12U,0x0FFFFFFFU);
 put32(disk+32U*512U+16U,0x0FFFFFFFU);put32(disk+32U*512U+20U,0x0FFFFFFFU);
 put32(disk+632U*512U+16U,0x0FFFFFFFU);put32(disk+632U*512U+20U,0x0FFFFFFFU);
 const uint32_t root_lba=1232U;const char filename[11]={'H','E','L','L','O',' ',' ',' ','T','X','T'};
 for(uint32_t i=0;i<11U;++i)disk[root_lba*512U+i]=static_cast<uint8_t>(filename[i]);disk[root_lba*512U+11U]=0x20U;put16(disk+root_lba*512U+26U,3U);put32(disk+root_lba*512U+28U,5U);
 uint8_t oversized_bpb[512U]{};oversized_bpb[510]=0x55U;oversized_bpb[511]=0xAAU;
 put16(oversized_bpb+11U,512U);oversized_bpb[13]=1U;put16(oversized_bpb+14U,32U);
 oversized_bpb[16]=2U;put32(oversized_bpb+32U,UINT32_MAX);put32(oversized_bpb+36U,0x02000000U);put32(oversized_bpb+44U,2U);
 sosos::storage::fat32::Geometry oversized_geometry{};
 assert(!sosos::storage::fat32::parse_bpb(oversized_bpb,0U,UINT64_MAX,&oversized_geometry));
 const uint8_t content[5]={'h','e','l','l','o'};for(uint32_t i=0;i<5U;++i)disk[1233U*512U+i]=content[i];
 const char dirname[11]={'S','U','B','D','I','R',' ',' ',' ',' ',' '};
 for(uint32_t i=0U;i<11U;++i)disk[root_lba*512U+32U+i]=static_cast<uint8_t>(dirname[i]);
 disk[root_lba*512U+43U]=0x10U;put16(disk+root_lba*512U+32U+26U,4U);
 const char nestedname[11]={'N','E','S','T',' ',' ',' ',' ','T','X','T'};
 for(uint32_t i=0U;i<11U;++i)disk[1234U*512U+i]=static_cast<uint8_t>(nestedname[i]);
 disk[1234U*512U+11U]=0x20U;put16(disk+1234U*512U+26U,5U);put32(disk+1234U*512U+28U,5U);
 for(uint32_t i=0U;i<5U;++i)disk[1235U*512U+i]=static_cast<uint8_t>("world"[i]);
 sosos::storage::BlockDevice device{nullptr,kSectors,512U,read_disk,write_disk,flush_disk};device.context=disk;
 sosos::storage::fat32::Volume volume;assert(volume.mount(device,0U));assert(volume.mounted());
 assert(!sosos::storage::fat32::valid_next_cluster(volume.geometry(),0x0FFFFFF0U));
 assert(sosos::storage::fat32::valid_next_cluster(volume.geometry(),0x0FFFFFF8U));
 char unterminated_path[257U];for(char& value:unterminated_path)value='A';unterminated_path[0]='/';
 sosos::storage::fat32::Volume::DirectoryEntry bad_stat{};assert(!volume.stat_path(unterminated_path,&bad_stat));
 char output[8]{};uint32_t count=0U;assert(volume.read_root_file(filename,output,sizeof(output),&count));assert(count==5U);for(uint32_t i=0;i<5U;++i)assert(static_cast<uint8_t>(output[i])==content[i]);
 assert(!volume.read_root_file(filename,output,4U,&count));uint8_t updated[600U];for(uint32_t i=0U;i<600U;++i)updated[i]=static_cast<uint8_t>('A'+(i%26U));const uint32_t root_flush_before=flush_count;
 watched_directory_lba=root_lba;watch_directory_write=true;
 assert(volume.write_root_file(filename,updated,600U));
 assert(!watch_directory_write&&flushes_at_directory_write>root_flush_before);uint8_t verify[600U]{};assert(volume.read_root_file(filename,verify,sizeof(verify),&count));assert(count==sizeof(verify));for(uint32_t i=0U;i<600U;++i)assert(verify[i]==updated[i]);assert(sosos::storage::fat32::le32(disk+32U*512U+12U)==0U);assert(sosos::storage::fat32::le32(disk+632U*512U+24U)==7U);assert(sosos::storage::fat32::le32(disk+632U*512U+28U)==0x0FFFFFFFU);
 uint8_t nested[8U]{};assert(volume.read_file("/SUBDIR/NEST.TXT",nested,sizeof(nested),&count));assert(count==5U);
 for(uint32_t i=0U;i<5U;++i)assert(nested[i]==static_cast<uint8_t>("world"[i]));
 sosos::storage::fat32::Volume::DirectoryEntry stat{};
 assert(volume.stat_path("/SUBDIR/NEST.TXT",&stat)&&stat.attributes==0x20U&&stat.size==5U);
 uint8_t range[3U]{};assert(volume.read_file_range("/SUBDIR/NEST.TXT",1U,range,sizeof(range),&count));assert(count==3U);
 assert(range[0]=='o'&&range[1]=='r'&&range[2]=='l');
 const uint8_t patch[2U]={'X','Y'};const uint32_t patch_flush_before=flush_count;
 watched_directory_lba=1234U;watch_directory_write=true;
 assert(volume.write_file_at("/SUBDIR/NEST.TXT",1U,patch,sizeof(patch)));
 assert(!watch_directory_write&&flushes_at_directory_write>patch_flush_before);
 uint8_t patched[8U]{};assert(volume.read_file("/SUBDIR/NEST.TXT",patched,sizeof(patched),&count));assert(count==5U);
 assert(patched[0]=='w'&&patched[1]=='X'&&patched[2]=='Y'&&patched[3]=='l'&&patched[4]=='d');
 uint8_t extended_patch[200U];for(uint32_t i=0U;i<sizeof(extended_patch);++i)extended_patch[i]=static_cast<uint8_t>(i^0x5AU);
 assert(volume.write_file_at("/SUBDIR/NEST.TXT",400U,extended_patch,sizeof(extended_patch)));
 uint8_t extended[600U]{};assert(volume.read_file("/SUBDIR/NEST.TXT",extended,sizeof(extended),&count));assert(count==sizeof(extended));
 for(uint32_t i=0U;i<5U;++i)assert(extended[i]==patched[i]);
 for(uint32_t i=5U;i<400U;++i)assert(extended[i]==0U);
 for(uint32_t i=0U;i<sizeof(extended_patch);++i)assert(extended[400U+i]==extended_patch[i]);
 uint8_t cross_sector_patch[80U];for(uint32_t i=0U;i<sizeof(cross_sector_patch);++i)cross_sector_patch[i]=static_cast<uint8_t>(0xE0U+i);
 assert(volume.write_file_at("/SUBDIR/NEST.TXT",520U,cross_sector_patch,sizeof(cross_sector_patch)));
 uint8_t cross_sector_check[80U]{};assert(volume.read_file_range("/SUBDIR/NEST.TXT",520U,cross_sector_check,sizeof(cross_sector_check),&count));
 assert(count==sizeof(cross_sector_check));for(uint32_t i=0U;i<count;++i)assert(cross_sector_check[i]==cross_sector_patch[i]);
 assert(!volume.write_file_at("/SUBDIR/NEST.TXT",UINT32_MAX-1U,cross_sector_patch,4U));
 assert(volume.write_file_at("/SUBDIR/NEST.TXT",1000U,nullptr,0U));
 assert(volume.stat_path("/SUBDIR/NEST.TXT",&stat)&&stat.size==600U);
 assert(volume.stat_path("/SUBDIR",&stat)&&(stat.attributes&0x10U)!=0U);
 const uint32_t replace_flush_before=flush_count;
 watched_directory_lba=1234U;watch_directory_write=true;
 assert(volume.write_file("/SUBDIR/NEST.TXT",updated,sizeof(updated)));
 assert(!watch_directory_write&&flushes_at_directory_write>replace_flush_before);
 uint8_t nested_updated[600U]{};assert(volume.read_file("/SUBDIR/NEST.TXT",nested_updated,sizeof(nested_updated),&count));assert(count==sizeof(nested_updated));
 for(uint32_t i=0U;i<600U;++i)assert(nested_updated[i]==updated[i]);
 uint8_t before_failed_replace[600U]{};
 assert(volume.read_file("/SUBDIR/NEST.TXT",before_failed_replace,
     sizeof(before_failed_replace),&count)&&count==sizeof(before_failed_replace));
 fail_next_flush=true;
 assert(!volume.write_file("/SUBDIR/NEST.TXT",content,sizeof(content)));
 uint8_t after_failed_replace[600U]{};
 assert(volume.read_file("/SUBDIR/NEST.TXT",after_failed_replace,
     sizeof(after_failed_replace),&count)&&count==sizeof(after_failed_replace));
 for(uint32_t i=0U;i<sizeof(before_failed_replace);++i)
  assert(before_failed_replace[i]==after_failed_replace[i]);
 assert(!volume.read_file("/SUBDIR/MISSING.TXT",nested,sizeof(nested),&count));
 const uint32_t flush_before=flush_count;
 watched_directory_lba=1234U;watch_directory_write=true;
 assert(volume.create_directory("/SUBDIR/INNER"));
 assert(!watch_directory_write&&flushes_at_directory_write>flush_before);
 assert(flush_count>flush_before);
 assert(volume.create_file("/SUBDIR/INNER/NEW.TXT"));
 sosos::storage::fat32::Volume::DirectoryEntry entry{};
 assert(volume.list_directory("/SUBDIR/INNER",0U,&entry));
 assert(entry.attributes==0x20U&&entry.size==0U);
 assert(!volume.list_directory("/SUBDIR/INNER",1U,&entry));
 assert(!volume.remove_directory("/SUBDIR/INNER"));
 assert(volume.remove_file("/SUBDIR/INNER/NEW.TXT"));
 assert(volume.stat_path("/SUBDIR/INNER",&stat)&&stat.first_cluster>=2U);
 fail_read_lba=1232U+(stat.first_cluster-2U);fail_next_read=true;
 assert(!volume.remove_directory("/SUBDIR/INNER"));
 assert(volume.remove_directory("/SUBDIR/INNER"));
 assert(!volume.list_directory("/SUBDIR/INNER",0U,&entry));
 fail_read_lba=root_lba;fail_next_read=true;
 assert(!volume.create_file("/FAIL.TXT"));
 assert(!volume.stat_path("/FAIL.TXT",&stat));
 fail_read_lba=root_lba;fail_next_read=true;
 assert(!volume.create_directory("/FAILDIR"));
 assert(!volume.stat_path("/FAILDIR",&stat));
 return 0;
}

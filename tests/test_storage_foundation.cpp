#include "sosos/block_device.hpp"
#include "sosos/ramfs.hpp"
#include "sosos/fat32.hpp"
#include "sosos/service_supervisor.hpp"
#include "sosos/shell.hpp"
#include "sosos/service_protocol.hpp"
#include <cassert>
#include <cstdint>
#include <cstring>
using namespace sosos;
struct Disk { uint8_t bytes[128U*512U]{}; };
static bool disk_read(void* c,uint64_t lba,uint32_t count,void* out) noexcept {auto& d=*static_cast<Disk*>(c);std::memcpy(out,d.bytes+lba*512U,count*512U);return true;}
static bool disk_write(void* c,uint64_t lba,uint32_t count,const void* in) noexcept {auto& d=*static_cast<Disk*>(c);std::memcpy(d.bytes+lba*512U,in,count*512U);return true;}
int main(){
 Disk disk{};storage::BlockDevice dev{&disk,128U,512U,disk_read,disk_write};assert(storage::valid(dev));uint8_t sector[512]{};assert(storage::write(dev,3U,1U,sector));assert(storage::read(dev,3U,1U,sector));assert(!storage::read(dev,128U,1U,sector));
 storage::RamFs<16U,256U> fs;assert(fs.mkdir("/etc")==storage::FsError::None);assert(fs.create_file("/etc/os.conf")==storage::FsError::None);const char cfg[]="boot=ramfs";assert(fs.write_file("/etc/os.conf",0U,cfg,sizeof(cfg))==storage::FsError::None);char readback[32]{};uint32_t got=0U;assert(fs.read_file("/etc/os.conf",0U,readback,sizeof(readback),&got)==storage::FsError::None);assert(got==sizeof(cfg)&&std::memcmp(cfg,readback,got)==0);storage::RamFs<16U,256U>::Entry e{};assert(fs.list("/etc",0U,&e)==storage::FsError::None);assert(std::strcmp(e.name,"os.conf")==0);assert(fs.unlink("/etc")==storage::FsError::NotEmpty);assert(fs.unlink("/etc/os.conf")==storage::FsError::None);assert(fs.unlink("/etc")==storage::FsError::None);
 services::Supervisor sm;assert(sm.add(2U,services::RestartPolicy::OnFailure,2U));assert(sm.started(2U,44U));assert(sm.exited(2U,44U,-1,100U));services::Record rec{};assert(sm.get(2U,&rec)&&rec.state==services::State::Starting&&rec.restart_count==1U);assert(sm.started(2U,45U));assert(sm.exited(2U,45U,0,200U));assert(sm.get(2U,&rec)&&rec.state==services::State::Disabled);
 shell::Command cmd{};assert(shell::parse("write '/etc/os config' hello",&cmd)==shell::Error::None);assert(cmd.argc==3U&&std::strcmp(cmd.argv[1],"/etc/os config")==0);char path[128];assert(shell::normalize_path("../tmp/./a","/home/user",path,sizeof(path))==shell::Error::None);assert(std::strcmp(path,"/home/tmp/a")==0);
 service::MessageHeader h{service::kProtocolVersion,static_cast<uint16_t>(service::Service::FileSystem),static_cast<uint16_t>(service::Operation::Read),1U,service::kMaxPayload,0};assert(service::valid(h));h.payload_bytes++;assert(!service::valid(h));h.payload_bytes=0U;h.operation=0xFFFFU;assert(!service::valid(h));
 uint8_t bpb[512]{};bpb[510]=0x55U;bpb[511]=0xAAU;bpb[11]=0U;bpb[12]=2U;bpb[13]=1U;bpb[14]=32U;bpb[16]=2U;bpb[32]=0x70U;bpb[33]=0x11U;bpb[34]=0x01U;bpb[35]=0U;bpb[36]=0x58U;bpb[37]=0x02U;bpb[38]=0U;bpb[39]=0U;bpb[44]=2U;
 storage::fat32::Geometry g{};assert(storage::fat32::parse_bpb(bpb,0U,100000U,&g));assert(g.cluster_count>=storage::fat32::kFat32MinClusters);uint32_t cluster_lba=0U;assert(storage::fat32::cluster_lba(g,2U,&cluster_lba)&&cluster_lba==1232U);uint32_t fat_sector=0U,fat_offset=0U;assert(storage::fat32::fat_entry_location(g,2U,&fat_sector,&fat_offset)&&fat_sector==32U&&fat_offset==8U);assert(storage::fat32::valid_next_cluster(g,3U));assert(storage::fat32::valid_next_cluster(g,0x0FFFFFFFU));assert(!storage::fat32::valid_next_cluster(g,1U));
 return 0;
}

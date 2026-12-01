#include "sosos/file_service_protocol.hpp"
#include <cassert>
int main(){
 using namespace sosos::service;
 using namespace sosos::service::filesystem;
 const auto header=make_header(Operation::Stat,42U,kPathBytes);
 assert(valid(header));
 const MessageHeader input_hello{kProtocolVersion,static_cast<uint16_t>(Service::Input),
  static_cast<uint16_t>(Operation::Hello),1U,0U,0};
 assert(valid(input_hello));
 assert(header.service==static_cast<uint16_t>(Service::FileSystem));
 assert(header.operation==static_cast<uint16_t>(Operation::Stat));
 assert(header.request_id==42U&&header.payload_bytes==kPathBytes);
 auto invalid=header;invalid.payload_bytes=kMaxPayload+1U;assert(!valid(invalid));
 invalid=header;invalid.version=0U;assert(!valid(invalid));
 invalid=header;invalid.service=99U;assert(!valid(invalid));
 const char valid_path[]="/README.TXT";
 const char invalid_path[4]={'/','t','m','p'};
 assert(terminated(valid_path,sizeof(valid_path)));
 assert(!terminated(invalid_path,sizeof(invalid_path)));
 assert(sizeof(PathRequest)==44U&&sizeof(WriteRequest)==44U);
 return 0;
}

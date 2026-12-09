#include "sosos/file_service_protocol.hpp"
#include <cassert>
int main(){
 using namespace sosos::service;
 using namespace sosos::service::filesystem;
 const auto header=make_header(Operation::Stat,42U,sizeof(PathRequest)-sizeof(MessageHeader));
 assert(valid(header));
 const MessageHeader input_hello{kProtocolVersion,static_cast<uint16_t>(Service::Input),
  static_cast<uint16_t>(Operation::Hello),1U,0U,0};
 assert(valid(input_hello));
 assert(header.service==static_cast<uint16_t>(Service::FileSystem));
 assert(header.operation==static_cast<uint16_t>(Operation::Stat));
 assert(header.request_id==42U&&header.payload_bytes==sizeof(RequestRouting)+kPathBytes);
 const RequestRouting routing=make_request_routing(0x1234U);
 assert(routing.magic==kRequestRoutingMagic&&
        routed_response_endpoint(routing)==0x1234U);
 auto invalid=header;invalid.payload_bytes=kMaxPayload+1U;assert(!valid(invalid));
 invalid=header;invalid.version=0U;assert(!valid(invalid));
 invalid=header;invalid.service=99U;assert(!valid(invalid));
 const char valid_path[]="/README.TXT";
 const char invalid_path[4]={'/','t','m','p'};
 assert(terminated(valid_path,sizeof(valid_path)));
 assert(!terminated(invalid_path,sizeof(invalid_path)));
 assert(sizeof(PathRequest)==56U&&sizeof(CreateRequest)==60U&&
        sizeof(OpenRequest)==60U&&sizeof(HandleRequest)==36U&&
        sizeof(ReadRequest)==44U&&sizeof(WriteRequest)==56U&&
        sizeof(ListRequest)==60U&&sizeof(ReplaceSharedRequest)==64U);
 ReplaceSharedRequest replacement{};
 replacement.bytes=128U;
 replacement.response_endpoint_low=0x12345678U;
 replacement.response_endpoint_high=0x9ABCDEF0U;
 replacement.shared_handle=0x1122334455667788ULL;
 const auto replace_header=make_header(Operation::ReplaceShared,7U,
     sizeof(replacement)-sizeof(replacement.header));
 assert(replace_header.payload_bytes==44U);
 const uint64_t response_endpoint=static_cast<uint64_t>(replacement.response_endpoint_low)|
     (static_cast<uint64_t>(replacement.response_endpoint_high)<<32U);
 assert(response_endpoint==0x9ABCDEF012345678ULL);
 return 0;
}

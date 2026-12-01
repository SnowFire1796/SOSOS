#include "sosos/usb_uhci.hpp"
#include "sosos/kernel.hpp"
#include <stdint.h>

namespace sosos {
namespace {
constexpr uint16_t kPciAddress=0xCF8U,kPciData=0xCFCU;
constexpr uint16_t kUhciCommand=0x00U,kUhciStatus=0x02U,kUhciInterrupt=0x04U;
constexpr uint16_t kUhciFrameNumber=0x06U,kUhciFrameBase=0x08U,kUhciSof=0x0CU;
constexpr uint16_t kUhciPort1=0x10U;
constexpr uint32_t kTerminate=1U,kQueueHead=2U,kTdActive=1U<<23U;
constexpr uint32_t kTdErrorMask=0x007E0000U;
constexpr uint32_t kFrameCount=1024U,kMaxControlData=128U,kMaxTd=20U;
constexpr uint8_t kPidOut=0xE1U,kPidIn=0x69U,kPidSetup=0x2DU;
struct alignas(16) Td { uint32_t link;volatile uint32_t status;uint32_t token,buffer; };
struct alignas(16) QueueHead { uint32_t horizontal;volatile uint32_t element; };
struct SetupPacket { uint8_t type,request;uint16_t value,index,length; } __attribute__((packed));
struct HidEndpoint {
 bool present{false};bool pending{false};bool slow{false};bool toggle{false};
 uint8_t address{0U},interval{1U},packet{8U},device{0U},interface_number{0U};
 uint16_t last_frame{0U};
 uint8_t report[8U]{};
};
alignas(4096) uint32_t frame_list[kFrameCount]{};
alignas(16) QueueHead control_queue_head{};
alignas(16) QueueHead keyboard_queue_head{};
alignas(16) QueueHead mouse_queue_head{};
alignas(16) Td transfer_descriptors[kMaxTd]{};
alignas(16) Td keyboard_td{};
alignas(16) Td mouse_td{};
alignas(4096) uint8_t dma_area[4096U]{};
uint8_t* const transfer_data=&dma_area[0U];
uint8_t* const keyboard_transfer_data=&dma_area[256U];
uint8_t* const mouse_transfer_data=&dma_area[512U];
uint8_t* const setup_data=&dma_area[768U];
uint16_t io_base=0U;
uint8_t device_address=1U;
bool controller_ready=false;
bool periodic_enabled=false;
bool low_speed=false;
HidEndpoint keyboard_endpoint{},mouse_endpoint{};
uint8_t scan_queue[128U]{};
uint32_t scan_head=0U,scan_tail=0U;
uint64_t scan_dropped=0U;
uint8_t mouse_buttons=0U;
int8_t mouse_dx=0,mouse_dy=0;
bool mouse_pending=false;

inline void out8(uint16_t port,uint8_t value) noexcept {__asm__ volatile("outb %0,%1"::"a"(value),"Nd"(port));}
inline void out16(uint16_t port,uint16_t value) noexcept {__asm__ volatile("outw %0,%1"::"a"(value),"Nd"(port));}
inline uint16_t in16(uint16_t port) noexcept {uint16_t v;__asm__ volatile("inw %1,%0":"=a"(v):"Nd"(port));return v;}
inline void out32(uint16_t port,uint32_t value) noexcept {__asm__ volatile("outl %0,%1"::"a"(value),"Nd"(port));}
inline uint32_t in32(uint16_t port) noexcept {uint32_t v;__asm__ volatile("inl %1,%0":"=a"(v):"Nd"(port));return v;}
void delay(uint32_t count) noexcept {for(uint32_t i=0U;i<count;++i)__asm__ volatile("pause");}
bool wait_frames(uint16_t count) noexcept {
 const uint16_t start=static_cast<uint16_t>(in16(static_cast<uint16_t>(io_base+kUhciFrameNumber))&0x03FFU);
 for(uint32_t spin=0U;spin<100000000U;++spin){
  const uint16_t now=static_cast<uint16_t>(in16(static_cast<uint16_t>(io_base+kUhciFrameNumber))&0x03FFU);
  if(static_cast<uint16_t>((now-start)&0x03FFU)>=count)return true;
  __asm__ volatile("pause");
 }
 return false;
}
uint32_t physical(const void* pointer) noexcept {return static_cast<uint32_t>(reinterpret_cast<uint64_t>(pointer));}
uint32_t pci_read(uint8_t bus,uint8_t device,uint8_t function,uint8_t offset) noexcept {
 const uint32_t address=0x80000000U|(static_cast<uint32_t>(bus)<<16U)|
  (static_cast<uint32_t>(device)<<11U)|(static_cast<uint32_t>(function)<<8U)|
  (static_cast<uint32_t>(offset)&0xFCU);
 out32(kPciAddress,address);return in32(kPciData);
}
void pci_write(uint8_t bus,uint8_t device,uint8_t function,uint8_t offset,uint32_t value) noexcept {
 const uint32_t address=0x80000000U|(static_cast<uint32_t>(bus)<<16U)|
  (static_cast<uint32_t>(device)<<11U)|(static_cast<uint32_t>(function)<<8U)|
  (static_cast<uint32_t>(offset)&0xFCU);
 out32(kPciAddress,address);out32(kPciData,value);
}
bool find_uhci() noexcept {
 for(uint8_t dev=0U;dev<32U;++dev){
  for(uint8_t function=0U;function<8U;++function){
  const uint32_t id=pci_read(0U,dev,function,0U);if(static_cast<uint16_t>(id)==0xFFFFU)continue;
  const uint32_t class_code=pci_read(0U,dev,function,8U);
  if(((class_code>>24U)&0xFFU)!=0x0CU||((class_code>>16U)&0xFFU)!=0x03U||
     ((class_code>>8U)&0xFFU)!=0x00U)continue;
  const uint32_t bar=pci_read(0U,dev,function,0x20U);
  if((bar&1U)==0U)continue;
  const uint32_t command=pci_read(0U,dev,function,4U);
  pci_write(0U,dev,function,4U,command|0x00000005U);
  io_base=static_cast<uint16_t>(bar&0xFFFCU);
  if(io_base!=0U)return true;
  }
 }
 return false;
}
void frame_schedule_control() noexcept {
 for(uint32_t i=0U;i<kFrameCount;++i)frame_list[i]=physical(&control_queue_head)|kQueueHead;
 __asm__ volatile("":::"memory");
}
uint8_t periodic_interval() noexcept {
 uint8_t interval=1U;
 if(keyboard_endpoint.present&&keyboard_endpoint.interval>interval)interval=keyboard_endpoint.interval;
 if(mouse_endpoint.present&&mouse_endpoint.interval>interval)interval=mouse_endpoint.interval;
 return interval;
}
void frame_schedule_interrupt() noexcept {
 keyboard_queue_head.horizontal=mouse_endpoint.present?(physical(&mouse_queue_head)|kQueueHead):kTerminate;
 mouse_queue_head.horizontal=kTerminate;
 keyboard_queue_head.element=keyboard_endpoint.pending?physical(&keyboard_td):kTerminate;
 mouse_queue_head.element=mouse_endpoint.pending?physical(&mouse_td):kTerminate;
 const uint32_t first=keyboard_endpoint.present?physical(&keyboard_queue_head):
  (mouse_endpoint.present?physical(&mouse_queue_head):kTerminate);
 const uint8_t interval=periodic_interval();
 for(uint32_t i=0U;i<kFrameCount;++i)
  frame_list[i]=first==kTerminate||((i%interval)!=0U)?kTerminate:(first|kQueueHead);
 __asm__ volatile("":::"memory");
}
uint32_t make_token(uint8_t pid,uint8_t address,uint8_t endpoint,bool toggle,uint16_t length) noexcept {
 const uint32_t encoded_length=length==0U?0x7FFU:static_cast<uint32_t>(length-1U);
 return static_cast<uint32_t>(pid)|(static_cast<uint32_t>(address)<<8U)|
  (static_cast<uint32_t>(endpoint)<<15U)|(toggle?1U<<19U:0U)|(encoded_length<<21U);
}
bool run_td_chain(uint32_t count) noexcept {
 if(count==0U||count>kMaxTd)return false;
 control_queue_head.horizontal=kTerminate;
 __asm__ volatile("":::"memory");
 control_queue_head.element=physical(&transfer_descriptors[0]);
 frame_schedule_control();
 for(uint32_t spin=0U;spin<12000000U;++spin){
  bool active=false;
  for(uint32_t i=0U;i<count;++i)
   if((transfer_descriptors[i].status&kTdActive)!=0U){active=true;break;}
  if(!active){__asm__ volatile("":::"memory");break;}
  if(spin==11999999U)return false;
  __asm__ volatile("pause");
 }
 for(uint32_t i=0U;i<count;++i)
  if((transfer_descriptors[i].status&kTdErrorMask)!=0U)return false;
 control_queue_head.element=kTerminate;
 return true;
}
bool control_transfer(uint8_t address,uint8_t max_packet,bool slow,
                      uint8_t type,uint8_t request,uint16_t value,uint16_t index,
                      uint8_t* data,uint16_t length) noexcept {
 if(length>kMaxControlData||max_packet==0U)return false;
 SetupPacket setup{type,request,value,index,length};
 auto* setup_bytes=reinterpret_cast<uint8_t*>(&setup);
 for(uint32_t i=0U;i<8U;++i)setup_data[i]=setup_bytes[i];
 uint32_t count=0U;
 auto append=[&](uint8_t pid,uint8_t toggle,uint8_t* buffer,uint16_t bytes) noexcept {
  if(count>=kMaxTd)return false;
  Td& td=transfer_descriptors[count];
  td.link=(count+1U<kMaxTd)?(physical(&transfer_descriptors[count+1U])|4U):kTerminate;
  td.status=0x19800000U|(slow?(1U<<26U):0U);
  td.token=make_token(pid,address,0U,toggle!=0U,bytes);
  td.buffer=bytes==0U?0U:physical(buffer);
  ++count;return true;
 };
 if(!append(kPidSetup,0U,setup_data,8U))return false;
 uint8_t toggle=1U;
 uint16_t offset=0U;
 while(offset<length){
  uint16_t packet=static_cast<uint16_t>(length-offset);
  if(packet>max_packet)packet=max_packet;
  uint8_t* target=&transfer_data[offset];
  if(!append(type&0x80U?kPidIn:kPidOut,toggle,target,packet))return false;
  toggle=static_cast<uint8_t>(toggle^1U);offset=static_cast<uint16_t>(offset+packet);
 }
 const uint8_t status_pid=(type&0x80U)!=0U?kPidOut:kPidIn;
 if(!append(status_pid,1U,nullptr,0U))return false;
 if(!run_td_chain(count))return false;
 if((type&0x80U)!=0U&&length!=0U&&data!=nullptr)
  for(uint32_t i=0U;i<length;++i)data[i]=transfer_data[i];
 return true;
}
bool get_descriptor(uint8_t address,uint8_t packet,bool slow,uint8_t descriptor_type,
                    uint8_t descriptor_index,uint8_t* output,uint16_t length) noexcept {
 return control_transfer(address,packet,slow,0x80U,6U,
  static_cast<uint16_t>((static_cast<uint16_t>(descriptor_type)<<8U)|descriptor_index),
  0U,output,length);
}
bool set_address(uint8_t address,bool slow) noexcept {
 return control_transfer(0U,8U,slow,0x00U,5U,address,0U,nullptr,0U);
}
uint8_t scan_code_for_usage(uint8_t usage,bool* extended) noexcept {
 *extended=false;
 static constexpr uint8_t letters[26U]={0x1EU,0x30U,0x2EU,0x20U,0x12U,0x21U,0x22U,0x23U,0x17U,0x24U,0x25U,0x26U,0x32U,0x31U,0x18U,0x19U,0x10U,0x13U,0x1FU,0x14U,0x16U,0x2FU,0x11U,0x2DU,0x15U,0x2CU};
 if(usage>=4U&&usage<=29U)return letters[usage-4U];
 if(usage>=30U&&usage<=39U){static constexpr uint8_t nums[10U]={2U,3U,4U,5U,6U,7U,8U,9U,10U,11U};return nums[usage-30U];}
 switch(usage){
 case 40U:return 0x1CU;case 41U:return 0x01U;case 42U:return 0x0EU;case 43U:return 0x0FU;case 44U:return 0x39U;
 case 45U:return 0x0CU;case 46U:return 0x0DU;case 47U:return 0x1AU;case 48U:return 0x1BU;case 49U:return 0x2BU;
 case 51U:return 0x27U;case 52U:return 0x28U;case 53U:return 0x29U;case 54U:return 0x33U;case 55U:return 0x34U;case 56U:return 0x35U;case 57U:return 0x3AU;
 case 58U:return 0x3BU;case 59U:return 0x3CU;case 60U:return 0x3DU;case 61U:return 0x3EU;case 62U:return 0x3FU;case 63U:return 0x40U;
 case 64U:return 0x41U;case 65U:return 0x42U;case 66U:return 0x43U;case 67U:return 0x44U;case 68U:return 0x57U;case 69U:return 0x58U;
 case 73U:*extended=true;return 0x52U;case 74U:*extended=true;return 0x47U;case 75U:*extended=true;return 0x49U;case 76U:*extended=true;return 0x53U;
 case 77U:*extended=true;return 0x4FU;case 78U:*extended=true;return 0x51U;case 79U:*extended=true;return 0x4DU;case 80U:*extended=true;return 0x4BU;
 case 81U:*extended=true;return 0x50U;case 82U:*extended=true;return 0x48U;
 default:return 0U;
 }
}
void enqueue_scan(uint8_t code) noexcept {
 if(scan_head-scan_tail>=128U){++scan_dropped;return;}
 scan_queue[scan_head&127U]=code;++scan_head;
}
void enqueue_usage(uint8_t usage,bool released) noexcept {
 bool extended=false;const uint8_t code=scan_code_for_usage(usage,&extended);if(code==0U)return;
 if(extended)enqueue_scan(0xE0U);
 enqueue_scan(static_cast<uint8_t>(code|(released?0x80U:0U)));
}
bool report_has(const uint8_t* report,uint8_t usage) noexcept {
 for(uint32_t i=2U;i<8U;++i)if(report[i]==usage)return true;
 return false;
}
void decode_keyboard_report(const uint8_t* report) noexcept {
 const uint8_t old_mod=keyboard_endpoint.report[0],new_mod=report[0];
 static constexpr uint8_t modifier_codes[8U]={0x1DU,0x2AU,0x38U,0x5BU,0x1DU,0x36U,0x38U,0x5CU};
 for(uint8_t bit=0U;bit<8U;++bit){
  const uint8_t mask=static_cast<uint8_t>(1U<<bit);
  if((old_mod&mask)!=(new_mod&mask)){
   if(bit==3U||bit==7U)enqueue_scan(0xE0U);
   enqueue_scan(static_cast<uint8_t>(modifier_codes[bit]|((new_mod&mask)==0U?0x80U:0U)));
  }
 }
 for(uint32_t i=2U;i<8U;++i){
  const uint8_t usage=keyboard_endpoint.report[i];
  if(usage!=0U&&!report_has(report,usage))enqueue_usage(usage,true);
 }
 for(uint32_t i=2U;i<8U;++i){
  const uint8_t usage=report[i];
  if(usage!=0U&&!report_has(keyboard_endpoint.report,usage))enqueue_usage(usage,false);
 }
 for(uint32_t i=0U;i<8U;++i)keyboard_endpoint.report[i]=report[i];
}
void usb_log(const char* message) noexcept {serial_write("SOSOS: USB: ");serial_write(message);serial_write("\n");}
void usb_log_value(const char* label,uint32_t value) noexcept {serial_write("SOSOS: USB: ");serial_write(label);serial_write_hex(value);serial_write("\n");}
bool enumerate_device(uint8_t address,bool slow,uint8_t depth) noexcept;
bool hub_port_status(uint8_t address,uint8_t packet,bool slow,uint8_t port,uint16_t* status) noexcept {
 if(status==nullptr)return false;uint8_t data[4U]{};
 if(!control_transfer(address,packet,slow,0xA3U,0U,0U,port,data,4U))return false;
 *status=static_cast<uint16_t>(data[0U]|(static_cast<uint16_t>(data[1U])<<8U));return true;
}
bool hub_port_feature(uint8_t address,uint8_t packet,bool slow,uint8_t request,uint16_t feature,uint8_t port) noexcept {
 return control_transfer(address,packet,slow,0x23U,request,feature,port,nullptr,0U);
}
bool enumerate_hub(uint8_t address,uint8_t packet,bool slow,uint8_t depth) noexcept {
 if(depth>=2U){usb_log("hub nesting limit reached");return false;}
 uint8_t descriptor[9U]{};
 if(!control_transfer(address,packet,slow,0xA0U,6U,0x2900U,0U,descriptor,sizeof(descriptor))||descriptor[0U]<7U||descriptor[1U]!=0x29U){
  usb_log("hub descriptor request failed");return false;
 }
 uint8_t ports=descriptor[2U];if(ports==0U)return false;if(ports>8U)ports=8U;
 usb_log_value("hub downstream ports = ",ports);
 for(uint8_t port=1U;port<=ports;++port)
  if(!hub_port_feature(address,packet,slow,3U,8U,port)){usb_log("hub port power request failed");return false;}
 if(!wait_frames(100U)){usb_log("hub power-good delay timed out");return false;}
 for(uint8_t port=1U;port<=ports;++port){
  uint16_t status=0U;if(!hub_port_status(address,packet,slow,port,&status)){usb_log("hub port status request failed");continue;}
  if((status&1U)==0U)continue;
  usb_log_value("hub connected port = ",port);
  if(!hub_port_feature(address,packet,slow,3U,4U,port)){usb_log("hub port reset request failed");continue;}
  if(!wait_frames(50U)){usb_log("hub port reset timed out");continue;}
  (void)hub_port_feature(address,packet,slow,1U,20U,port);
  if(!hub_port_status(address,packet,slow,port,&status)){usb_log("hub port status after reset failed");continue;}
  if((status&2U)==0U){usb_log("hub child port did not enable");continue;}
  const bool child_low=(status&0x0200U)!=0U;
  const bool child_high=(status&0x0400U)!=0U;
  if(child_high){usb_log("high-speed hub child is unsupported by UHCI");continue;}
  (void)enumerate_device(0U,child_low,static_cast<uint8_t>(depth+1U));
 }
 return true;
}
bool enumerate_device(uint8_t address,bool slow,uint8_t depth) noexcept {
 uint8_t first[8U]{};
 if(!get_descriptor(address,8U,slow,1U,0U,first,8U)){usb_log("device descriptor request failed");return false;}
 const uint8_t packet=first[7U];if(packet!=8U&&packet!=16U&&packet!=32U&&packet!=64U)return false;
 const uint8_t assigned=device_address++;
 if(!set_address(assigned,slow)){usb_log("SET_ADDRESS failed");return false;}
 if(!wait_frames(2U))return false;
 uint8_t device_desc[18U]{};
 if(!get_descriptor(assigned,packet,slow,1U,0U,device_desc,18U)){usb_log("full device descriptor failed");return false;}
 uint8_t config_head[9U]{};
 if(!get_descriptor(assigned,packet,slow,2U,0U,config_head,9U)){usb_log("configuration header failed");return false;}
 const uint16_t total=static_cast<uint16_t>(config_head[2U]|(static_cast<uint16_t>(config_head[3U])<<8U));
 if(total<9U||total>kMaxControlData){usb_log("configuration descriptor exceeds bounded parser");return false;}
 uint8_t config[kMaxControlData]{};
 if(!get_descriptor(assigned,packet,slow,2U,0U,config,total)){usb_log("configuration descriptor body failed");return false;}
 const uint8_t configuration=config[5U];
 uint8_t interface_number=0U,interface_class=0U,interface_subclass=0U,interface_protocol=0U;
 bool have_interface=false;
 uint8_t found_address=0U,found_packet=0U,found_interval=1U,found_protocol=0U,found_subclass=0U,found_interface=0U;
 for(uint16_t offset=0U;offset+2U<=total;){
  const uint8_t length=config[offset],type=config[offset+1U];
  if(length<2U||static_cast<uint32_t>(offset)+length>total)break;
  if(type==4U&&length>=9U){
   interface_number=config[offset+2U];interface_class=config[offset+5U];
   interface_subclass=config[offset+6U];interface_protocol=config[offset+7U];
   have_interface=interface_class==3U&&
    ((interface_subclass==1U&&(interface_protocol==1U||interface_protocol==2U))||
     (interface_subclass==0U&&interface_protocol==0U));
   usb_log_value("interface class/sub/proto = ",(static_cast<uint32_t>(interface_class)<<16U)|(static_cast<uint32_t>(interface_subclass)<<8U)|interface_protocol);
  }else if(type==5U&&length>=7U){
   usb_log_value("endpoint address/attributes/packet = ",(static_cast<uint32_t>(config[offset+2U])<<16U)|(static_cast<uint32_t>(config[offset+3U])<<8U)|config[offset+4U]);
   if(have_interface&&(config[offset+2U]&0x80U)!=0U&&(config[offset+3U]&3U)==3U){
    found_address=config[offset+2U];found_packet=static_cast<uint8_t>(config[offset+4U]);
    found_interval=config[offset+6U];found_protocol=interface_protocol;found_subclass=interface_subclass;found_interface=interface_number;
    break;
   }
  }
  offset=static_cast<uint16_t>(offset+length);
 }
 if(device_desc[4U]==9U){
  if(!control_transfer(assigned,packet,slow,0x00U,9U,configuration,0U,nullptr,0U)){usb_log("hub SET_CONFIGURATION failed");return false;}
  usb_log("USB hub configured");
  return enumerate_hub(assigned,packet,slow,depth);
 }
 if(found_address==0U||found_packet==0U){usb_log("no HID boot keyboard/mouse interrupt-IN endpoint");return false;}
 if(!control_transfer(assigned,packet,slow,0x00U,9U,configuration,0U,nullptr,0U)){usb_log("SET_CONFIGURATION failed");return false;}
 if(found_subclass==1U&&!control_transfer(assigned,packet,slow,0x21U,0x0BU,0U,found_interface,nullptr,0U)){usb_log("HID SET_PROTOCOL failed");return false;}
 (void)control_transfer(assigned,packet,slow,0x21U,0x0AU,0U,found_interface,nullptr,0U);
 HidEndpoint* target=found_protocol==1U?&keyboard_endpoint:&mouse_endpoint;
 if(target->present)return false;
 target->present=true;target->slow=slow;target->address=found_address;target->packet=found_packet;
 target->interval=found_interval==0U?1U:found_interval;
 target->device=assigned;target->interface_number=found_interface;
 target->pending=false;target->last_frame=0U;
 usb_log(found_protocol==1U?"boot keyboard interface ready":(found_subclass==1U?"boot mouse interface ready":"generic HID mouse interface ready"));
 return true;
}
bool enumerate_port(uint8_t port_number) noexcept {
 const uint16_t port=static_cast<uint16_t>(io_base+kUhciPort1+static_cast<uint16_t>(port_number)*2U);
 uint16_t status=in16(port);if((status&1U)==0U)return false;
 usb_log(port_number==0U?"root port 1 connected":"root port 2 connected");
 out16(port,0x0200U);if(!wait_frames(50U)){usb_log("root port reset timed out");return false;}
 out16(port,0U);if(!wait_frames(10U)){usb_log("root port recovery timed out");return false;}
 status=in16(port);if((status&1U)==0U){usb_log("device disconnected during reset");return false;}
 out16(port,0x0004U);if(!wait_frames(10U)){usb_log("root port enable timed out");return false;}
 status=in16(port);if((status&0x0004U)==0U){usb_log("root port did not enable");return false;}
 const bool slow=(status&0x0100U)!=0U;
 return enumerate_device(0U,slow,0U);
}
bool start_controller() noexcept {
 out16(static_cast<uint16_t>(io_base+kUhciCommand),0x0002U);delay(500000U);
 out16(static_cast<uint16_t>(io_base+kUhciCommand),0U);
 out16(static_cast<uint16_t>(io_base+kUhciStatus),0x003FU);
 out16(static_cast<uint16_t>(io_base+kUhciInterrupt),0U);
 out16(static_cast<uint16_t>(io_base+kUhciFrameNumber),0U);
 out32(static_cast<uint16_t>(io_base+kUhciFrameBase),physical(frame_list));
 out8(static_cast<uint16_t>(io_base+kUhciSof),0x40U);
 control_queue_head.horizontal=kTerminate;control_queue_head.element=kTerminate;
 frame_schedule_control();
 out16(static_cast<uint16_t>(io_base+kUhciCommand),0x00C1U);
 delay(500000U);
 return (in16(static_cast<uint16_t>(io_base+kUhciStatus))&0x0020U)==0U;
}
uint32_t poll_endpoint(HidEndpoint& endpoint,QueueHead& qh,Td& td,uint8_t* dma,uint8_t* output,uint32_t capacity) noexcept {
 if(!endpoint.present||output==nullptr||capacity==0U)return 0U;
 const uint16_t frame=static_cast<uint16_t>(in16(static_cast<uint16_t>(io_base+kUhciFrameNumber))&0x03FFU);
 if(endpoint.pending){
  if((td.status&kTdActive)!=0U)return 0U;
  const uint32_t status=td.status;
  __asm__ volatile("":::"memory");
  endpoint.pending=false;endpoint.last_frame=frame;qh.element=kTerminate;
  if((status&kTdErrorMask)!=0U)return 0U;
  endpoint.toggle=!endpoint.toggle;
  uint32_t actual=(status&0x7FFU)+1U;if(actual>endpoint.packet)actual=endpoint.packet;
  if(actual>capacity)actual=capacity;
  for(uint32_t i=0U;i<actual;++i)output[i]=dma[i];
  return actual;
 }
 if(!periodic_enabled){frame_schedule_interrupt();periodic_enabled=true;}
 const uint8_t interval=periodic_interval();
 if((frame%interval)!=0U||frame==endpoint.last_frame)return 0U;
 endpoint.last_frame=frame;
 td.link=kTerminate;td.status=0x19800000U|(endpoint.slow?(1U<<26U):0U);
 td.token=make_token(kPidIn,endpoint.device,static_cast<uint8_t>(endpoint.address&0x0FU),endpoint.toggle,endpoint.packet);
 td.buffer=physical(dma);
 __asm__ volatile("":::"memory");
 qh.element=physical(&td);
 endpoint.pending=true;
 return 0U;
}
}
bool usb_uhci_init() noexcept {
 controller_ready=false;periodic_enabled=false;keyboard_endpoint={};mouse_endpoint={};
 scan_head=0U;scan_tail=0U;mouse_pending=false;
 if(!find_uhci())return false;
 if(!start_controller())return false;
 controller_ready=true;
 (void)enumerate_port(0U);
 (void)enumerate_port(1U);
 for(uint32_t i=0U;i<kFrameCount;++i)frame_list[i]=kTerminate;
 __asm__ volatile("":::"memory");
 return true;
}
uint32_t usb_keyboard_read_scancodes(uint8_t* output,uint32_t capacity) noexcept {
 if(!controller_ready||output==nullptr||capacity==0U)return 0U;
 uint8_t report[8U]{};
 const uint32_t received=poll_endpoint(keyboard_endpoint,keyboard_queue_head,keyboard_td,keyboard_transfer_data,report,8U);
 if(received>=8U)decode_keyboard_report(report);
 uint32_t count=scan_head-scan_tail;if(count>capacity)count=capacity;
 for(uint32_t i=0U;i<count;++i)output[i]=scan_queue[(scan_tail+i)&127U];
 scan_tail+=count;return count;
}
bool usb_mouse_read_report(UsbMouseReport* output) noexcept {
 if(!controller_ready||output==nullptr||!mouse_endpoint.present)return false;
 uint8_t report[8U]{};
 const uint32_t received=poll_endpoint(mouse_endpoint,mouse_queue_head,mouse_td,mouse_transfer_data,report,8U);
 if(received>=3U){
  mouse_buttons=report[0U];mouse_dx=static_cast<int8_t>(report[1U]);
  mouse_dy=static_cast<int8_t>(report[2U]);mouse_pending=true;
 }
 if(!mouse_pending)return false;
 *output={mouse_buttons,mouse_dx,mouse_dy};mouse_pending=false;return true;
}
bool usb_uhci_keyboard_present() noexcept {return controller_ready&&keyboard_endpoint.present;}
bool usb_uhci_mouse_present() noexcept {return controller_ready&&mouse_endpoint.present;}
}

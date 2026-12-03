#include "sosos/keyboard_scancode.hpp"
#include <cassert>
int main(){
 sosos::input::Set1Decoder decoder;
 assert(decoder.feed(0x23U)=='h');
 assert(decoder.feed(0xA3U)=='\0');
 assert(decoder.feed(0x2AU)=='\0');
 assert(decoder.feed(0x23U)=='H');
 assert(decoder.feed(0xA3U)=='\0');
 assert(decoder.feed(0xAAU)=='\0');
 assert(decoder.feed(0x3AU)=='\0');
 assert(decoder.feed(0x23U)=='H');
 assert(decoder.feed(0xA3U)=='\0');
 assert(decoder.feed(0x2AU)=='\0');
 assert(decoder.feed(0x23U)=='h');
 assert(decoder.feed(0xAAU)=='\0');
 assert(decoder.feed(0xE0U)=='\0');
 assert(decoder.feed(0x48U)=='\0');
 assert(decoder.feed(0x12U)=='E');
 assert(decoder.feed(0x26U)=='L');
 assert(decoder.feed(0x26U)=='L');
 assert(decoder.feed(0x19U)=='P');
 assert(decoder.feed(0x1CU)=='\n');
 assert(decoder.feed(0xE0U)=='\0');
 assert(decoder.feed(0x1CU)=='\n');
 assert(decoder.feed(0xE0U)=='\0');
 assert(decoder.feed(0x9CU)=='\0');
 assert(decoder.feed(0x02U)=='1');
 assert(decoder.feed(0x82U)=='\0');
 assert(decoder.feed(0x2AU)=='\0');
 assert(decoder.feed(0x02U)=='!');
 assert(decoder.feed(0x82U)=='\0');
 assert(decoder.feed(0xAAU)=='\0');
 assert(decoder.feed(0x0EU)=='\b');
 assert(decoder.feed(0x0FU)=='\t');
 return 0;
}

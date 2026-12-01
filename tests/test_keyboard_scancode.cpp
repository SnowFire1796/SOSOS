#include "sosos/keyboard_scancode.hpp"
#include "sosos/input_protocol.hpp"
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
 assert(decoder.feed(0x02U)=='1');
 assert(decoder.feed(0x82U)=='\0');
 assert(decoder.feed(0x2AU)=='\0');
 assert(decoder.feed(0x02U)=='!');
 assert(decoder.feed(0x82U)=='\0');
 assert(decoder.feed(0xAAU)=='\0');
 assert(decoder.feed(0x0EU)=='\b');
 assert(decoder.feed(0x0FU)=='\t');
 sosos::input::KeyEvent good{sosos::input::kEventVersion,'a',{0U,0U,0U}};
 sosos::input::KeyEvent bad_version{2U,'a',{0U,0U,0U}};
 sosos::input::KeyEvent bad_reserved{sosos::input::kEventVersion,'a',{1U,0U,0U}};
 sosos::input::KeyEvent bad_character{sosos::input::kEventVersion,0xFFU,{0U,0U,0U}};
 assert(sosos::input::valid(good));
 assert(!sosos::input::valid(bad_version));
 assert(!sosos::input::valid(bad_reserved));
 assert(!sosos::input::valid(bad_character));
 return 0;
}

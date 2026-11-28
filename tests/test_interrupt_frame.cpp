#include "sosos/interrupt_frame.hpp"
#include <cstdlib>
#include <iostream>

int main() {
    using sosos::InterruptFrame;
    if (sizeof(InterruptFrame) != 168U ||
        offsetof(InterruptFrame, r15) != 0U ||
        offsetof(InterruptFrame, rax) != 112U ||
        offsetof(InterruptFrame, vector) != 120U ||
        offsetof(InterruptFrame, rip) != 128U ||
        offsetof(InterruptFrame, cs) != 136U ||
        offsetof(InterruptFrame, rflags) != 144U ||
        offsetof(InterruptFrame, rsp) != 152U ||
        offsetof(InterruptFrame, ss) != 160U) {
        return EXIT_FAILURE;
    }
    std::cout << "PASS: interrupt frame ABI layout, SS:RSP, and IRETQ offsets\n";
    return EXIT_SUCCESS;
}

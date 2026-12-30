#include "ol_loader/stub.hpp"

#include <cstddef>
#include <initializer_list>
#include <utility>

namespace ol::loader {

namespace {

/* Puts instructions one after the other. */
class CodeWriter {
  public:
    /* A jump whose distance is filled in later. */
    struct Jump {
        size_t end;
        size_t size; /* of the distance */
    };

    CodeWriter &bytes(std::initializer_list<uint8_t> bytes) {
        code_.insert(code_.end(), bytes);
        return *this;
    }

    /* The bytes of an instruction, followed by a number in it. */
    CodeWriter &with32(std::initializer_list<uint8_t> instruction, uint32_t number) {
        return bytes(instruction).number(number);
    }

    CodeWriter &with64(std::initializer_list<uint8_t> instruction, uint64_t number) {
        return bytes(instruction).number(number);
    }

    CodeWriter &loadRax(uint64_t number) { return with64({0x48, 0xb8}, number); }
    CodeWriter &call(uint64_t address) { return loadRax(address).bytes({0xff, 0xd0}); }

    /* Over at most 127 bytes. */
    Jump jumpIfNotZero() {
        bytes({0x75, 0x00});
        return {.end = code_.size(), .size = 1};
    }

    /* Over any distance. */
    Jump jumpFarIfNotZero() {
        with32({0x0f, 0x85}, 0);
        return {.end = code_.size(), .size = 4};
    }

    /* The jump goes to what is written next. */
    void land(Jump jump) {
        const size_t distance = code_.size() - jump.end;
        for (size_t i = 0; i < jump.size; i++) {
            code_[jump.end - jump.size + i] = static_cast<uint8_t>(distance >> (8 * i));
        }
    }

    /* Around everything else in a routine, for threads that are in it. The first may change rax, the second rcx. */
    CodeWriter &enter(uint64_t inside) { return loadRax(inside).bytes({0xf0, 0xff, 0x00}); }              /* lock inc dword [rax] */
    CodeWriter &leave(uint64_t inside) { return with64({0x48, 0xb9}, inside).bytes({0xf0, 0xff, 0x09}); } /* lock dec dword [rcx] */

    MachineCode take() { return std::move(code_); }

  private:
    template <typename T> CodeWriter &number(T number) {
        for (size_t i = 0; i < sizeof number; i++) {
            code_.push_back(static_cast<uint8_t>(number >> (8 * i)));
        }
        return *this;
    }

    MachineCode code_;
};

} // namespace

MachineCode padTrampoline(uint64_t previous, uint64_t corePad, uint64_t inside) {
    CodeWriter code;
    code.enter(inside);
    code.bytes({0x53});             /* push rbx */
    code.bytes({0x41, 0x54});       /* push r12 */
    code.bytes({0x41, 0x55});       /* push r13 */
    code.bytes({0x48, 0x89, 0xf3}); /* mov rbx, rsi (the controller's state) */
    code.call(previous);
    code.bytes({0x41, 0x89, 0xc5}); /* mov r13d, eax (the result) */
    code.bytes({0x85, 0xc0});       /* test eax, eax */
    const CodeWriter::Jump failed = code.jumpIfNotZero();

    code.bytes({0x8b, 0x3b});                   /* mov edi, [rbx] (the buttons) */
    code.bytes({0x0f, 0xb6, 0x73, 0x04});       /* movzx esi, byte [rbx+4] (the sticks) */
    code.bytes({0x83, 0xee, 0x80});             /* sub esi, 0x80 */
    code.bytes({0x0f, 0xb6, 0x53, 0x05});       /* movzx edx, byte [rbx+5] */
    code.bytes({0x83, 0xea, 0x80});             /* sub edx, 0x80 */
    code.bytes({0x0f, 0xb6, 0x4b, 0x06});       /* movzx ecx, byte [rbx+6] */
    code.bytes({0x83, 0xe9, 0x80});             /* sub ecx, 0x80 */
    code.bytes({0x44, 0x0f, 0xb6, 0x43, 0x07}); /* movzx r8d, byte [rbx+7] */
    code.bytes({0x41, 0x83, 0xe8, 0x80});       /* sub r8d, 0x80 */
    code.call(corePad);
    code.bytes({0x31, 0x03});             /* xor [rbx], eax (hides or presses these buttons for the game) */
    code.bytes({0x48, 0xc1, 0xe8, 0x20}); /* shr rax, 32 */
    code.bytes({0x89, 0x43, 0x04});       /* mov [rbx+4], eax (both sticks) */

    code.land(failed);
    code.bytes({0x44, 0x89, 0xe8}); /* mov eax, r13d */
    code.bytes({0x41, 0x5d});       /* pop r13 */
    code.bytes({0x41, 0x5c});       /* pop r12 */
    code.bytes({0x5b});             /* pop rbx */
    code.leave(inside);
    code.bytes({0xc3});             /* ret */
    return code.take();
}

MachineCode renderTrampoline(uint64_t previous, uint64_t coreRender, uint64_t inside) {
    CodeWriter code;
    code.enter(inside);
    code.bytes({0x53});                   /* push rbx */
    code.bytes({0x41, 0x54});             /* push r12 */
    code.bytes({0x48, 0x83, 0xec, 0x08}); /* sub rsp, 8 (aligns the stack for the calls) */
    code.bytes({0x48, 0x89, 0xfb});       /* mov rbx, rdi (the holder) */
    code.call(previous);
    code.bytes({0x49, 0x89, 0xc4}); /* mov r12, rax (the result) */
    code.bytes({0x48, 0x89, 0xdf}); /* mov rdi, rbx */
    code.call(coreRender);
    code.bytes({0x4c, 0x89, 0xe0});       /* mov rax, r12 */
    code.bytes({0x48, 0x83, 0xc4, 0x08}); /* add rsp, 8 */
    code.bytes({0x41, 0x5c});             /* pop r12 */
    code.bytes({0x5b});                   /* pop rbx */
    code.leave(inside);
    code.bytes({0xc3});                   /* ret */
    return code.take();
}

MachineCode imageTrampoline(uint64_t previous, uint64_t coreImage, uint64_t inside) {
    CodeWriter code;
    code.enter(inside);
    code.bytes({0x48, 0x83, 0xec, 0x38});       /* sub rsp, 0x38 (for the arguments; keeps the stack aligned) */
    code.bytes({0x48, 0x89, 0x3c, 0x24});       /* mov [rsp], rdi */
    code.bytes({0x48, 0x89, 0x74, 0x24, 0x08}); /* mov [rsp+0x08], rsi */
    code.bytes({0x48, 0x89, 0x54, 0x24, 0x10}); /* mov [rsp+0x10], rdx */
    code.bytes({0x48, 0x89, 0x4c, 0x24, 0x18}); /* mov [rsp+0x18], rcx */
    code.bytes({0x4c, 0x89, 0x44, 0x24, 0x20}); /* mov [rsp+0x20], r8 */
    code.bytes({0x4c, 0x89, 0x4c, 0x24, 0x28}); /* mov [rsp+0x28], r9 */
    code.call(coreImage);
    code.bytes({0x48, 0x85, 0xc0}); /* test rax, rax */
    const CodeWriter::Jump served = code.jumpIfNotZero();

    code.bytes({0x48, 0x8b, 0x3c, 0x24});       /* mov rdi, [rsp] */
    code.bytes({0x48, 0x8b, 0x74, 0x24, 0x08}); /* mov rsi, [rsp+0x08] */
    code.bytes({0x48, 0x8b, 0x54, 0x24, 0x10}); /* mov rdx, [rsp+0x10] */
    code.bytes({0x48, 0x8b, 0x4c, 0x24, 0x18}); /* mov rcx, [rsp+0x18] */
    code.bytes({0x4c, 0x8b, 0x44, 0x24, 0x20}); /* mov r8, [rsp+0x20] */
    code.bytes({0x4c, 0x8b, 0x4c, 0x24, 0x28}); /* mov r9, [rsp+0x28] */
    code.call(previous);

    code.land(served);
    code.bytes({0x48, 0x83, 0xc4, 0x38}); /* add rsp, 0x38 */
    code.leave(inside);
    code.bytes({0xc3});                   /* ret */
    return code.take();
}

MachineCode soundTrampoline(uint64_t previous, uint64_t coreSound) {
    CodeWriter code;
    code.bytes({0x53});                   /* push rbx */
    code.bytes({0x41, 0x54});             /* push r12 */
    code.bytes({0x48, 0x83, 0xec, 0x08}); /* sub rsp, 8 (aligns the stack for the calls) */
    code.bytes({0x48, 0x89, 0xfb});       /* mov rbx, rdi (the sound) */
    code.call(previous);
    code.bytes({0x49, 0x89, 0xc4}); /* mov r12, rax (the result) */
    code.bytes({0x48, 0x89, 0xdf}); /* mov rdi, rbx */
    code.bytes({0x0f, 0xb6, 0xf0}); /* movzx esi, al */
    code.call(coreSound);
    code.bytes({0x4c, 0x89, 0xe0});       /* mov rax, r12 */
    code.bytes({0x48, 0x83, 0xc4, 0x08}); /* add rsp, 8 */
    code.bytes({0x41, 0x5c});             /* pop r12 */
    code.bytes({0x5b});                   /* pop rbx */
    code.bytes({0xc3});                   /* ret */
    return code.take();
}

MachineCode memoryStub(uint64_t previous, uint64_t request, uint64_t systemCall, uint64_t size, uint64_t codeSize, uint64_t wanted) {
    static_assert(offsetof(MemoryRequest, inside) == 0x00 && offsetof(MemoryRequest, isTaken) == 0x04);
    static_assert(offsetof(MemoryRequest, stage) == 0x08 && offsetof(MemoryRequest, protectResult) == 0x0c);
    static_assert(offsetof(MemoryRequest, region) == 0x10);
    constexpr uint32_t mmapNumber = 477;
    constexpr uint32_t mprotectNumber = 74;
    constexpr uint32_t readOnly = 1;
    constexpr uint32_t readAndWrite = 3;
    constexpr uint32_t privateAnonymous = 0x1002;
    constexpr uint32_t wordSize = 8;
    CodeWriter code;
    const auto setStage = [&code](uint32_t stage) { code.with32({0xc7, 0x43, 0x08}, stage); }; /* mov dword [rbx+8], stage */
    code.bytes({0x53});                   /* push rbx */
    code.bytes({0x41, 0x54});             /* push r12 */
    code.bytes({0x48, 0x83, 0xec, 0x08}); /* sub rsp, 8 (aligns the stack for the calls) */
    code.with64({0x48, 0xbb}, request);   /* mov rbx, request */
    code.bytes({0xf0, 0xff, 0x03});       /* lock inc dword [rbx] */
    code.call(previous);
    code.bytes({0x41, 0x89, 0xc4}); /* mov r12d, eax (the result) */
    code.with32({0xb8}, 1);         /* mov eax, 1 */
    code.bytes({0x87, 0x43, 0x04}); /* xchg [rbx+4], eax */
    code.bytes({0x85, 0xc0});       /* test eax, eax */
    const CodeWriter::Jump taken = code.jumpFarIfNotZero();

    setStage(MemoryRequest::Asks);
    code.with64({0x48, 0xbf}, wanted);                           /* mov rdi, wanted */
    code.with32({0xbe}, static_cast<uint32_t>(size));            /* mov esi, size */
    code.with32({0xba}, readAndWrite);                           /* mov edx, 3 */
    code.with32({0x41, 0xba}, privateAnonymous);                 /* mov r10d, 0x1002 */
    code.bytes({0x49, 0x83, 0xc8, 0xff});                        /* or r8, -1 */
    code.bytes({0x45, 0x31, 0xc9});                              /* xor r9d, r9d */
    code.with64({0x49, 0xbb}, systemCall);                       /* mov r11, systemCall */
    code.with32({0xb8}, mmapNumber);                             /* mov eax, 477 */
    code.bytes({0x41, 0xff, 0xd3});                              /* call r11 */
    code.bytes({0x48, 0x89, 0x43, 0x10});                        /* mov [rbx+0x10], rax */
    code.bytes({0xa9, 0xff, 0x0f, 0x00, 0x00});                  /* test eax, 0xfff (an error is not the start of a page) */
    const CodeWriter::Jump refused = code.jumpFarIfNotZero();

    setStage(MemoryRequest::Fills);
    code.bytes({0x48, 0x89, 0xc7});                              /* mov rdi, rax */
    code.with32({0xb9}, static_cast<uint32_t>(size / wordSize)); /* mov ecx, size / 8 */
    code.bytes({0xfc, 0xf3, 0x48, 0xab});                        /* cld; rep stosq */

    setStage(MemoryRequest::Protects);
    code.bytes({0x48, 0x89, 0xc7});                       /* mov rdi, rax */
    code.with32({0xbe}, static_cast<uint32_t>(codeSize)); /* mov esi, codeSize */
    code.with32({0xba}, readOnly);                        /* mov edx, 1 */
    code.with64({0x49, 0xbb}, systemCall);                /* mov r11, systemCall */
    code.with32({0xb8}, mprotectNumber);                  /* mov eax, 74 */
    code.bytes({0x41, 0xff, 0xd3});                       /* call r11 */
    code.bytes({0x89, 0x43, 0x0c});                       /* mov [rbx+0xc], eax */

    code.land(refused);
    setStage(MemoryRequest::Done);
    code.land(taken);
    code.bytes({0x44, 0x89, 0xe0});       /* mov eax, r12d */
    code.bytes({0xf0, 0xff, 0x0b});       /* lock dec dword [rbx] */
    code.bytes({0x48, 0x83, 0xc4, 0x08}); /* add rsp, 8 */
    code.bytes({0x41, 0x5c});             /* pop r12 */
    code.bytes({0x5b});                   /* pop rbx */
    code.bytes({0xc3});                   /* ret */
    return code.take();
}

MachineCode releaseStub(uint64_t previous, uint64_t request, uint64_t systemCall, uint64_t region, uint64_t size) {
    constexpr uint32_t munmapNumber = 73;
    CodeWriter code;
    const auto setStage = [&code](uint32_t stage) { code.with32({0xc7, 0x43, 0x08}, stage); }; /* mov dword [rbx+8], stage */
    code.bytes({0x53});                   /* push rbx */
    code.bytes({0x41, 0x54});             /* push r12 */
    code.bytes({0x48, 0x83, 0xec, 0x08}); /* sub rsp, 8 (aligns the stack for the calls) */
    code.with64({0x48, 0xbb}, request);   /* mov rbx, request */
    code.bytes({0xf0, 0xff, 0x03});       /* lock inc dword [rbx] */
    code.call(previous);
    code.bytes({0x41, 0x89, 0xc4}); /* mov r12d, eax (the result) */
    code.with32({0xb8}, 1);         /* mov eax, 1 */
    code.bytes({0x87, 0x43, 0x04}); /* xchg [rbx+4], eax */
    code.bytes({0x85, 0xc0});       /* test eax, eax */
    const CodeWriter::Jump taken = code.jumpFarIfNotZero();

    setStage(MemoryRequest::Asks);
    code.with64({0x48, 0xbf}, region);                /* mov rdi, region */
    code.with32({0xbe}, static_cast<uint32_t>(size)); /* mov esi, size */
    code.with64({0x49, 0xbb}, systemCall);            /* mov r11, systemCall */
    code.with32({0xb8}, munmapNumber);                /* mov eax, 73 */
    code.bytes({0x41, 0xff, 0xd3});                   /* call r11 */
    code.bytes({0x89, 0x43, 0x0c});                   /* mov [rbx+0xc], eax */
    setStage(MemoryRequest::Done);

    code.land(taken);
    code.bytes({0x44, 0x89, 0xe0});       /* mov eax, r12d */
    code.bytes({0xf0, 0xff, 0x0b});       /* lock dec dword [rbx] */
    code.bytes({0x48, 0x83, 0xc4, 0x08}); /* add rsp, 8 */
    code.bytes({0x41, 0x5c});             /* pop r12 */
    code.bytes({0x5b});                   /* pop rbx */
    code.bytes({0xc3});                   /* ret */
    return code.take();
}

MachineCode padProbe(uint64_t previous, uint64_t probe, uint64_t lock, uint64_t lockEnter, uint64_t native, uint64_t lockLeave) {
    static_assert(offsetof(PadProbe, calls) == 0x04 && offsetof(PadProbe, isBusy) == 0x08 && offsetof(PadProbe, rounds) == 0x0c);
    static_assert(offsetof(PadProbe, stage) == 0x10 && offsetof(PadProbe, result) == 0x20 && offsetof(PadProbe, last) == 0x40);
    static_assert(offsetof(PadProbe, context) == 0x60);
    CodeWriter code;
    const auto setStage = [&code](uint32_t stage) { code.with32({0xc7, 0x43, 0x10}, stage); }; /* mov dword [rbx+0x10], stage */
    code.bytes({0x53});                   /* push rbx */
    code.bytes({0x41, 0x54});             /* push r12 */
    code.bytes({0x48, 0x83, 0xec, 0x08}); /* sub rsp, 8 (aligns the stack for the calls) */
    code.with64({0x48, 0xbb}, probe);     /* mov rbx, probe */
    code.bytes({0xf0, 0xff, 0x03});       /* lock inc dword [rbx] */
    code.call(previous);
    code.bytes({0x41, 0x89, 0xc4});       /* mov r12d, eax (the result) */
    code.bytes({0xf0, 0xff, 0x43, 0x04}); /* lock inc dword [rbx+4] */
    code.with32({0xb8}, 1);               /* mov eax, 1 */
    code.bytes({0x87, 0x43, 0x08});       /* xchg [rbx+8], eax */
    code.bytes({0x85, 0xc0});             /* test eax, eax */
    const CodeWriter::Jump busy = code.jumpIfNotZero();

    setStage(1);
    code.with64({0x48, 0xbf}, lock); /* mov rdi, lock */
    code.call(lockEnter);
    setStage(2);
    code.bytes({0x31, 0xc0});             /* xor eax, eax */
    code.bytes({0x48, 0x89, 0x43, 0x20}); /* mov [rbx+0x20], rax */
    code.bytes({0x48, 0x89, 0x43, 0x28}); /* mov [rbx+0x28], rax */
    code.bytes({0x48, 0x8d, 0x7b, 0x60}); /* lea rdi, [rbx+0x60] */
    code.call(native);
    setStage(3);
    code.with64({0x48, 0xbf}, lock);
    code.call(lockLeave);
    code.bytes({0x0f, 0x10, 0x43, 0x20}); /* movups xmm0, [rbx+0x20] */
    code.bytes({0x0f, 0x11, 0x43, 0x40}); /* movups [rbx+0x40], xmm0 */
    code.bytes({0xff, 0x43, 0x0c});       /* inc dword [rbx+0xc] */
    setStage(0);
    code.with32({0xc7, 0x43, 0x08}, 0); /* mov dword [rbx+8], 0 */

    code.land(busy);
    code.bytes({0x44, 0x89, 0xe0});       /* mov eax, r12d */
    code.bytes({0xf0, 0xff, 0x0b});       /* lock dec dword [rbx] */
    code.bytes({0x48, 0x83, 0xc4, 0x08}); /* add rsp, 8 */
    code.bytes({0x41, 0x5c});             /* pop r12 */
    code.bytes({0x5b});                   /* pop rbx */
    code.bytes({0xc3});                   /* ret */
    return code.take();
}

} // namespace ol::loader

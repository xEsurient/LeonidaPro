/* Not in the test builds. */
#ifndef OL_CHECK_ONLY

#include "ol_loader/shared_memory.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <csetjmp>
#include <csignal>
#include <cstring>
#include <iterator>
#include <vector>

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <ps5/kernel.h>

#include "ol_loader/log.hpp"
#include "ol_loader/system_memory.hpp"

namespace ol::loader {

namespace {

/* void(uint32_t *count): counts one. */
#ifdef __aarch64__ /* only for the tests */
constexpr uint32_t routine[] = {0xb9400001, 0x11000421, 0xb9000001, 0xd65f03c0};
#else
constexpr uint8_t routine[] = {0xff, 0x07, 0xc3}; /* inc dword [rdi]; ret */
#endif

/* Every word is another one, so that pages in the wrong place are noticed too. */
uint64_t wordAt(size_t place) {
    constexpr uint64_t mix = 0x9e3779b97f4a7c15;
    return (place + 1) * mix;
}

void make(std::span<uint8_t> bytes, size_t codeSize) {
    for (size_t at = 0; at < bytes.size(); at += sizeof(uint64_t)) {
        const uint64_t word = wordAt(at);
        std::memcpy(&bytes[at], &word, sizeof word);
    }
    for (size_t at = 0; at < codeSize; at += pageSize) {
        std::memcpy(&bytes[at], routine, sizeof routine);
    }
}

jmp_buf wayOut;

extern "C" void leaveCrash(int /*signal*/) {
    _longjmp(wayOut, 1);
}

struct Fill {
    std::span<uint8_t> bytes;
    size_t codeSize;
};

struct Run {
    uint8_t *start;
    size_t codeSize;
    volatile uint32_t count;
};

} // namespace

bool survives(void (*work)(void *), void *what) {
    constexpr std::array crashes = {SIGSEGV, SIGBUS, SIGILL};
    std::array<struct sigaction, crashes.size()> before = {};
    struct sigaction ours = {};
    ours.sa_handler = leaveCrash;
    ours.sa_flags = SA_NODEFER; /* it does not return, so nothing would let the next one through again */
    sigemptyset(&ours.sa_mask);
    for (size_t i = 0; i < crashes.size(); i++) {
        if (sigaction(crashes[i], &ours, &before[i]) != 0) {
            while (i > 0) {
                i--;
                sigaction(crashes[i], &before[i], nullptr);
            }
            return false;
        }
    }
    volatile bool isDone = false;
    if (_setjmp(wayOut) == 0) {
        work(what);
        isDone = true;
    }
    for (size_t i = 0; i < crashes.size(); i++) {
        sigaction(crashes[i], &before[i], nullptr);
    }
    return isDone;
}

std::optional<SharedMemory> SharedMemory::create(size_t size, size_t codeSize) {
    constexpr mode_t everybody = 0777; /* the game is another user */
    removeName();                      /* from a loader that was stopped halfway */
    const mode_t before = umask(0);
    const int file = shm_open(name.data(), O_CREAT | O_EXCL | O_RDWR, everybody);
    const int openError = errno;
    umask(before);
    if (file < 0) {
        log("shared: the system makes none, error ", openError);
        return std::nullopt;
    }
    void *start = MAP_FAILED;
    if (ftruncate(file, static_cast<off_t>(size)) == 0) {
        start = mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, file, 0);
    }
    const int mapError = errno;
    close(file);
    if (start == MAP_FAILED) {
        log("shared: the system gives no ", Hex{size}, " bytes, error ", mapError);
        removeName();
        return std::nullopt;
    }
    SharedMemory memory({static_cast<uint8_t *>(start), size}, codeSize);
    Fill fill = {.bytes = memory.bytes_, .codeSize = codeSize};
    const auto work = [](void *what) {
        const auto &all = *static_cast<Fill *>(what);
        make(all.bytes, all.codeSize);
    };
    if (!survives(work, &fill)) {
        log("shared: the memory cannot be filled");
        removeName();
        return std::nullopt;
    }
    return memory;
}

SharedMemory::~SharedMemory() {
    if (!bytes_.empty()) {
        munmap(bytes_.data(), bytes_.size());
    }
}

void SharedMemory::removeName() {
    shm_unlink(name.data());
}

bool SharedMemory::isAsMade(std::span<const uint8_t> now) const {
    std::vector<uint8_t> wanted(bytes_.size());
    make(wanted, codeSize_);
    return std::ranges::equal(now, wanted);
}

const char *SharedMemory::tryHere() const {
    const int file = shm_open(name.data(), O_RDWR, 0);
    if (file < 0) {
        return "it cannot be opened again";
    }
    void *const place = mmap(nullptr, bytes_.size(), PROT_READ | PROT_WRITE, MAP_SHARED, file, 0);
    close(file);
    if (place == MAP_FAILED) {
        return "it cannot be mapped again";
    }
    const auto address = reinterpret_cast<uint64_t>(place);
    const pid_t self = getpid();
    const char *problem = nullptr;
    Run run = {.start = static_cast<uint8_t *>(place), .codeSize = codeSize_, .count = 0};
    const auto work = [](void *what) {
        auto &all = *static_cast<Run *>(what);
        for (size_t at = 0; at < all.codeSize; at += pageSize) {
            reinterpret_cast<void (*)(volatile uint32_t *)>(all.start + at)(&all.count);
        }
    };
    if (mprotect(place, codeSize_, PROT_READ) != 0 || !isOwnEntry(self, address, codeSize_, PROT_READ)) {
        problem = "its code gets no entry of its own";
    } else if (kernel_mprotect(self, address, codeSize_, PROT_READ | PROT_EXEC) != 0 ||
               !isOwnEntry(self, address, codeSize_, PROT_READ | PROT_EXEC)) {
        problem = "it does not get the right to run";
    } else if (!survives(work, &run) || run.count != codeSize_ / pageSize) {
        problem = "code in it does not run";
    }
    munmap(place, bytes_.size());
    return problem;
}

} // namespace ol::loader

#endif

#include "fake_process.hpp"

#include "ol_loader/log.hpp"

#include <cstring>

/* The game is this program, and can hide its code as the console does. */

using namespace ol::loader;

FakeProcess fakeProcess;

/* Reading hidden code says yes and copies nothing. */
bool Process::readBytes(uint64_t address, std::span<uint8_t> out) const {
    if (!fakeProcess.hidesCode || address < fakeProcess.base || address >= fakeProcess.codeEnd) {
        std::memcpy(out.data(), reinterpret_cast<const void *>(address), out.size());
    }
    return true;
}

uint64_t Process::readPointer(uint64_t address) const {
    return read<uint64_t>(address).value_or(0);
}

std::optional<uint64_t> Process::startedAt() const {
    return fakeProcess.start;
}

uint64_t Process::base() const {
    return fakeProcess.base;
}

bool ol::loader::gainDebuggerRights() {
    return true;
}

std::optional<RunningTitle> ol::loader::findRunningTitle(const char *const *titleIds) {
    for (const char *const *id = titleIds; *id; id++) {
        if (fakeProcess.title == *id) {
            return RunningTitle{.process = Process(1), .title = fakeProcess.title};
        }
    }
    return std::nullopt;
}

std::optional<std::string> ol::loader::installedVersion(const std::string & /*title*/) {
    return fakeProcess.version.empty() ? std::nullopt : std::optional(fakeProcess.version);
}

void ol::loader::detail::logLine(const char * /*line*/) {}

#include "ol_loader/log.hpp"
#include "ol_loader/process.hpp"

#include <cstring>
#include <fstream>
#include <sstream>
#include <string>

/* The game is this program. */

using namespace ol::loader;

bool Process::readBytes(uint64_t address, std::span<uint8_t> out) const {
    std::memcpy(out.data(), reinterpret_cast<const void *>(address), out.size());
    return true;
}

bool Process::write(uint64_t address, Bytes bytes) const {
    std::memcpy(reinterpret_cast<void *>(address), bytes.data(), bytes.size());
    return true;
}

/* Of the machine that the tests run on, in the steps of its clock. A process that ended but is still listed is gone. */
std::optional<uint64_t> Process::startedAt() const {
    std::ifstream file("/proc/" + std::to_string(id_) + "/stat");
    std::string text;
    if (!std::getline(file, text)) {
        return std::nullopt;
    }
    std::istringstream fields(text.substr(text.rfind(')') + 2));
    std::string state;
    fields >> state;
    std::string skipped;
    constexpr int32_t between = 18;
    for (int32_t i = 0; i < between; i++) {
        fields >> skipped;
    }
    uint64_t start = 0;
    return fields >> start && state != "Z" && state != "X" ? std::optional(start) : std::nullopt;
}

std::string lastNotification;

void ol::loader::detail::logLine(const char * /*line*/) {}

void ol::loader::detail::showNotification(const char *message) {
    lastNotification = message;
}

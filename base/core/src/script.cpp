#include "ol/script.hpp"

#include "core/after_script.hpp"
#include "core/script_slot.hpp"
#include "ol/log.hpp"
#include "ol/memory.hpp"
#include "ol/native.hpp"
#include "ol/text.hpp"

namespace ol {

namespace {

/* What a thread's variable points to while a script runs on it. Natives only read which script that is. */
struct Context {
    uintptr_t functions;
    uintptr_t script;
    uint8_t unknown[0x90];
};

static_assert(sizeof(Context) == 0xa0, "the context must match the game");

constexpr uintptr_t stateAt = 0x34c;
constexpr uintptr_t numberAt = 0x350;
constexpr uintptr_t handlerAt = 0x380;
constexpr uint8_t ended = 7;

alignas(16) Context context;
uintptr_t distance; /* from the end of a thread's variables back to the one with the script, the same in each thread */
bool hasFailed;

uintptr_t endOfThread() {
#ifdef __x86_64__
    uintptr_t end = 0;
    __asm__ volatile("movq %%fs:0, %0" : "=r"(end));
    return end;
#else
    return 0;
#endif
}

/* After a task of the core was put into one, its object starts with another table. */
bool isScript(uintptr_t table) {
    return table == addresses::scriptThreadClass.get() || isOwnScriptTable(table);
}

volatile uintptr_t &slotAt(uintptr_t address) {
    return *reinterpret_cast<volatile uintptr_t *>(address);
}

/* Puts the context into one empty variable of this thread after the other, until the game says that the script is
 * running. The first thing that the game does there is to read that one variable, so a wrong one changes nothing. */
void findSlot(uintptr_t end, uint32_t number) {
    constexpr uintptr_t most = 0x1800;
    for (uintptr_t back = sizeof(uintptr_t); back <= most; back += sizeof(uintptr_t)) {
        volatile uintptr_t &slot = slotAt(end - back);
        if (slot != 0) {
            continue;
        }
        slot = reinterpret_cast<uintptr_t>(&context);
        const uint32_t running = runningScript();
        slot = 0;
        if (running == number) {
            distance = back;
            break;
        }
    }
    hasFailed = distance == 0;
    char text[96];
    TextWriter out(text);
    if (hasFailed) {
        out.append("script: no way to take part in one was found");
    } else {
        out.append("script: takes part in number ", static_cast<int32_t>(number), ", at ", static_cast<int32_t>(distance));
    }
    log(text);
}

} // namespace

uintptr_t (*threadEnd)() = endOfThread;

uintptr_t mainScript() {
    constexpr uintptr_t most = 16;
    const uintptr_t list = memory::readPointer(addresses::scriptThreads.get());
    uintptr_t oldest = 0;
    uint32_t lowest = 0;
    for (uintptr_t i = 0; list != 0 && i < most; i++) {
        const uintptr_t script = memory::readPointer(list + (i * sizeof(uintptr_t)));
        if (script == 0 || !isScript(memory::read<uintptr_t>(script)) ||
            memory::read<uint8_t>(script + stateAt) == ended || memory::readPointer(script + handlerAt) == 0) {
            continue;
        }
        const auto number = memory::read<uint32_t>(script + numberAt);
        if (number != 0 && (oldest == 0 || number < lowest)) {
            oldest = script;
            lowest = number;
        }
    }
    return oldest;
}

void resetScriptSlot() {
    distance = 0;
    hasFailed = false;
}

uint32_t runningScript() {
    uint32_t number = 0;
    if (addresses::objectNumber.isKnown()) {
        addresses::objectNumber.function<void(uint32_t *)>()(&number);
    }
    return number;
}

ScriptScope::ScriptScope() {
    if (runningScript() != 0) {
        isOn_ = true;
        return;
    }
    if (hasFailed || !addresses::objectNumber.isKnown() || !addresses::scriptThreads.isKnown() ||
        !addresses::scriptThreadClass.isKnown() || !addresses::scriptContextClass.isKnown()) {
        return;
    }
    const uintptr_t script = mainScript();
    const uintptr_t end = script != 0 ? threadEnd() : 0;
    if (end == 0) {
        return;
    }
    context = {.functions = addresses::scriptContextClass.get(), .script = script, .unknown = {}};
    if (distance == 0) {
        findSlot(end, memory::read<uint32_t>(script + numberAt));
    }
    if (distance == 0 || slotAt(end - distance) != 0) {
        return;
    }
    slot_ = end - distance;
    slotAt(slot_) = reinterpret_cast<uintptr_t>(&context);
    isOn_ = true;
}

ScriptScope::~ScriptScope() {
    if (slot_ != 0) {
        slotAt(slot_) = 0;
    }
}

} // namespace ol

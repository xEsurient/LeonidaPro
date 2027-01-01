#pragma once

#include "game.hpp"

#include "core/script_slot.hpp"
#include "ol/ol.hpp"

#include <cstring>
#include <deque>
#include <vector>

namespace ol::fake {

/*
 * Two scripts of the game, one that runs and one whose objects have methods:
 *
 *     ScriptObjects::use();
 *     ScriptObjects::Object &object = ScriptObjects::add(kind);
 *     ScriptObjects::offer(name, object);
 *     ScriptObjects::method(object, theMethod, 0x100, [](const std::vector<uint64_t> &arguments) { return 5; });
 */
class ScriptObjects {
  public:
    using Method = uint64_t (*)(const std::vector<uint64_t> &arguments); /* the object is the first of them */

    static constexpr uint32_t running = 3;
    static constexpr uint32_t owner = 7;

    struct Object {
        uintptr_t itsClass = 0;
        uint8_t data[0x100] = {};

        [[nodiscard]] uintptr_t address() const { return reinterpret_cast<uintptr_t>(this); }
        void keep(uint32_t place, const Object &other) {
            const uintptr_t address = other.address();
            std::memcpy(reinterpret_cast<uint8_t *>(this) + place, &address, sizeof address);
        }
    };

    static inline int32_t calls;
    static inline int32_t locks;
    static inline int32_t released;  /* contexts that were given back */
    static inline bool comesToAnEnd; /* or else a method stops somewhere */

    static void use() {
        calls = 0;
        locks = 0;
        released = 0;
        comesToAnEnd = true;
        objects_.clear();
        classes_.clear();
        methods_.clear();
        services_.clear();
        offered_ = {};
        for (Thread &thread : threads_) {
            thread = {};
            setField(thread.data, 0, reinterpret_cast<uintptr_t>(threadClass()));
            setState(static_cast<uint32_t>(&thread - threads_), 2);
            setField(thread.data, 0x350, static_cast<uint32_t>(&thread - threads_));
        }
        std::memset(program_, 0, sizeof program_);
        others_ = reinterpret_cast<uintptr_t>(program_);
        setField(program_, 0xe8, reinterpret_cast<uintptr_t>(code_));
        setField(program_, 0x148, reinterpret_cast<uintptr_t>(&others_));
        setField(tables_, 0x15a8 + (2 * 0x40), reinterpret_cast<uintptr_t>(offered_.data()));
        setField(tables_, 0x15b4 + (2 * 0x40), static_cast<uint32_t>(sizeof(uintptr_t)));
        functions_[0xa0 / 8] = reinterpret_cast<uintptr_t>(+[](uintptr_t /*context*/, uint32_t /*isLast*/) {});
        functions_[0xb8 / 8] = reinterpret_cast<uintptr_t>(goOn);
        context_ = {};
        context_.functions = reinterpret_cast<uintptr_t>(functions_);
        context_.uses = 1;
        run(running);
        variables_[0] = reinterpret_cast<uintptr_t>(&context_);
        variables_[1] = tablesPointer_;
        update();
        test::put(addresses::objectNumber, runningNumber);
        test::put(addresses::scriptFind, find);
        test::put(addresses::scriptEnter, enter);
        test::put(addresses::scriptInvoke, invoke);
        test::put(addresses::scriptContextPool, +[](uintptr_t /*context*/) { released++; });
        test::put(addresses::scriptPooledContextClass, functions_);
        test::put(addresses::scriptServices, &header_);
        test::put(addresses::scriptObjects, &tablesPointer_);
        threadWords_[2 + 4] = reinterpret_cast<uintptr_t>(&runThread);
        test::put(addresses::scriptThreadClass, threadClass());
        test::put(addresses::scriptRoutine, &runThread);
        list_[0] = reinterpret_cast<uintptr_t>(threads_[owner].data);
        setField(threads_[owner].data, 0x380, reinterpret_cast<uintptr_t>(list_));
        test::put(addresses::scriptThreads, &listPointer_);
        test::put(addresses::inventoryLock, &locks);
        test::put(addresses::lockEnter, +[](uintptr_t lock) { ++*reinterpret_cast<int32_t *>(lock); });
        test::put(addresses::lockLeave, +[](uintptr_t lock) { --*reinterpret_cast<int32_t *>(lock); });
        test::put(values::scriptVariable, 2 * sizeof(uintptr_t));
        test::put(values::scriptObjectsVariable, sizeof(uintptr_t));
        threadEnd = [] { return reinterpret_cast<uintptr_t>(&variables_[2]); };
    }

    static Object &add(const ScriptObject::Kind &kind) {
        Class &itsClass = classes_.emplace_back();
        setField(itsClass.data, 0x10, kind.id);
        setField(itsClass.data, 0x50, reinterpret_cast<uintptr_t>(program_));
        setField(itsClass.data, 0x58, reinterpret_cast<uintptr_t>(itsClass.methods));
        setField(itsClass.data, 0x7e, kind.methods);
        Object &object = objects_.emplace_back();
        object.itsClass = reinterpret_cast<uintptr_t>(itsClass.data);
        return object;
    }

    /* Lets the other scripts find it by this name. */
    static void offer(uint32_t name, const Object &object) {
        offered_.push_back(object.address() | (uint64_t{1} << 56U));
        const auto place = static_cast<uint32_t>(offered_.size() - 1);
        services_.push_back({.unknown1 = 0,
                             .name = name,
                             .unknown2 = 0,
                             .script = owner,
                             .object = 0xb0000002 | (place << 4U),
                             .unknown3 = 0});
        update();
    }

    /* Puts it where the method says, with this place in the program. */
    static void method(const Object &object, const ScriptObject::Method &method, uint32_t place, Method runs) {
        auto *const itsClass = reinterpret_cast<Class *>(object.itsClass);
        itsClass->methods[method.slot] = place;
        std::memcpy(code_ + place, &method.starts, sizeof method.starts);
        test::put(method.code, place);
        methods_.push_back({.place = place, .runs = runs});
    }

    /* As in another version of the game. */
    static void changeCode(uint32_t place) { code_[place] ^= 1U; }
    static void setState(uint32_t script, uint8_t state) { threads_[script].data[0x34c] = state; }
    static void run(uint32_t script) {
        script_ = reinterpret_cast<uintptr_t>(threads_[script].data);
        context_.script = script_;
    }
    /* The turn of the script that has the objects, and of all that comes after it. */
    static void runOwner() {
        uintptr_t functions = 0;
        std::memcpy(&functions, threads_[owner].data, sizeof functions);
        reinterpret_cast<const decltype(&runThread) *>(functions)[4](threads_[owner].data);
    }
    /* As when only the menu made a context, for natives. */
    static void runNone() { context_.functions = reinterpret_cast<uintptr_t>(threadClass()); }
    static void detachThread() { variables_[1] = 0; }

    /* Whether everything is as before a call. */
    static bool isPutBack() {
        return variables_[0] == reinterpret_cast<uintptr_t>(&context_) && locks == 0 && context_.script == script_ &&
               context_.state == 0 && context_.uses == 1;
    }

  private:
    static constexpr uint32_t count_ = 8;

    static void runThread(void * /*script*/) {}
    static uintptr_t *threadClass() { return &threadWords_[2]; }

    struct Thread {
        alignas(8) uint8_t data[0x400];
    };

    struct Class {
        alignas(8) uint8_t data[0x80];
        uint64_t methods[0x100];
    };

    struct Context {
        uintptr_t functions;
        uintptr_t script;
        uint8_t state;
        uint8_t uses;
        uint8_t unknown[0x8e];
    };

    struct Service {
        uint32_t unknown1;
        uint32_t name;
        uint32_t unknown2;
        uint32_t script;
        uint32_t object;
        uint32_t unknown3;
    };

    struct Code {
        uint32_t place;
        uint32_t flags;
        uintptr_t program;
    };

    struct Known {
        uint32_t place;
        Method runs;
    };

    template <typename T> static void setField(uint8_t *data, size_t place, T value) {
        std::memcpy(data + place, &value, sizeof value);
    }

    static void update() {
        const auto count = static_cast<uint32_t>(services_.size());
        const void *const first = services_.data();
        std::memcpy(header_, &count, sizeof count);
        std::memcpy(header_ + 4, &first, sizeof first);
        setField(tables_, 0x15a8 + (2 * 0x40), reinterpret_cast<uintptr_t>(offered_.data()));
    }

    static uintptr_t find(uint32_t number) {
        return number < count_ ? reinterpret_cast<uintptr_t>(threads_[number].data) : 0;
    }

    static void runningNumber(uint32_t *out) {
        *out = 0;
        if (variables_[0] != 0) {
            const auto *const context = reinterpret_cast<const Context *>(variables_[0]);
            std::memcpy(out, reinterpret_cast<const uint8_t *>(context->script) + 0x350, sizeof *out);
        }
    }

    /* The game takes the context that is there, also for the same script. */
    static void enter(uintptr_t script, uintptr_t /*context*/, uint8_t *visit, uint32_t /*use*/, uint32_t /*number*/) {
        setField(visit, 0x0, context_.script);
        setField(visit, 0x8, script);
        setField(visit, 0x10, variables_[0]);
        setField(visit, 0x18, variables_[0]);
        setField(visit, 0x20, context_.state);
        context_.script = script;
        context_.state = 2;
        context_.uses++;
    }

    static void goOn(Context *context, const uint8_t *visit) {
        std::memcpy(&context->script, visit, sizeof context->script);
    }

    static void invoke(Context *context, const Code *code, uint32_t count, const uint64_t *arguments, uint64_t *result,
                       uint32_t results) {
        calls++;
        if (context != &context_ || context->script != find(owner) || context->uses != 2 || locks != 1 ||
            code->program != reinterpret_cast<uintptr_t>(program_)) {
            return;
        }
        for (const Known &known : methods_) {
            if (known.place == code->place && comesToAnEnd) {
                const uint64_t answer = known.runs({arguments, arguments + count});
                if (results == 1) {
                    *result = answer;
                }
                context->state = 2;
            }
        }
    }

    static inline std::deque<Object> objects_;
    static inline std::deque<Class> classes_;
    static inline std::vector<Known> methods_;
    static inline std::vector<Service> services_;
    static inline std::vector<uint64_t> offered_;
    static inline Thread threads_[count_];
    static inline Context context_;
    static inline uintptr_t script_; /* that has its turn */
    static inline uintptr_t variables_[3];
    static inline uintptr_t functions_[0x20];
    static inline uintptr_t others_;
    alignas(8) static inline uint8_t program_[0x150];
    alignas(8) static inline uint8_t code_[0x1000];
    alignas(8) static inline uint8_t tables_[0x1800];
    static inline uintptr_t tablesPointer_ = reinterpret_cast<uintptr_t>(tables_);
    alignas(8) static inline uint8_t header_[0x10];
    static inline uintptr_t threadWords_[2 + 14];
    static inline uintptr_t list_[16];
    static inline const void *listPointer_ = list_;
};

} // namespace ol::fake

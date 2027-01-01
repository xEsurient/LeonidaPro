#include "common/tasks.hpp"

#include "common/entity_data.hpp"

using namespace ol;

bool isUsingPhone(const Person &person) {
    constexpr uintptr_t besideTheRest = 0x658; /* the list with what somebody does while they sit, walk or drive */
    constexpr uint32_t phone = 0x162;
    if (!areKnown(needs<taskNeeds>)) {
        return false;
    }
    auto *const find = menu::addresses::taskFind.function<uintptr_t(uintptr_t first, uintptr_t second, uint32_t kind, bool inBoth)>();
    const uintptr_t tasks = dataOf(person, menu::addresses::personTasks);
    if (tasks == 0) {
        return false;
    }
    const uintptr_t list = memory::readPointer(tasks + besideTheRest);
    return list != 0 && find(list, list, phone, true) != 0;
}

#include "core/active_list.hpp"

#include "core/page_tree.hpp"
#include "core/store.hpp"
#include "ol/log.hpp"

namespace ol {

namespace {

struct Switch {
    const bool *value;
    const char *name;
    const char *label;
    const ActiveName *rule;                    /* can be nullptr */
    const bool *with[ActiveName::mostMains]; /* those of the rule, where there are some */

    [[nodiscard]] bool isOn() const {
        bool counts = !with[0];
        for (const bool *const main : with) {
            counts = counts || (main && *main);
        }
        return *value && counts;
    }
};

constexpr int32_t mostSwitches = 160;

Switch switches[mostSwitches];
int32_t used;

/* Whether "Turn everything off" ends it, and it does more than to change the looks. One that is not saved is something that
 * runs right now, which the feature ends in its `stop`. */
bool isEnded(const bool *value) {
    if (!settingFor(value)) {
        return true;
    }
    for (const Feature *const feature : menuDefinition.features) {
        if (feature->switches != Switches::End) {
            continue;
        }
        for (const Setting &setting : feature->settings) {
            if (setting.toggle() == value) {
                return !setting.isOnAtFirst();
            }
        }
    }
    return false;
}

const ActiveName *ruleFor(const char *label) {
    for (const ActiveName &rule : menuDefinition.activeNames) {
        if (sameText(rule.label, label)) {
            return &rule;
        }
    }
    return nullptr;
}

/* A page can show the switch of another one. */
void add(const bool &value, const char *label) {
    for (int32_t i = 0; i < used; i++) {
        if (switches[i].value == &value) {
            return;
        }
    }
    const ActiveName *const rule = ruleFor(label);
    const ActiveName::Rule how = rule ? rule->rule : ActiveName::Rule::Usual;
    if (how == ActiveName::Rule::Never || (how == ActiveName::Rule::Usual && !isEnded(&value))) {
        return;
    }
    if (used == mostSwitches) {
        log("[ol] too many switches for the list of what is on");
        return;
    }
    switches[used++] = {.value = &value, .name = rule && rule->name ? rule->name : label, .label = label, .rule = rule, .with = {}};
}

/* The pages from the first one to the one that is looked at. Some lead back to others. */
struct Way {
    const Page *pages[FoundRow::mostSteps + 1];
    int32_t depth;

    [[nodiscard]] bool has(const Page &page) const {
        for (int32_t i = 0; i <= depth; i++) {
            if (pages[i] == &page) {
                return true;
            }
        }
        return false;
    }
};

// NOLINTNEXTLINE(misc-no-recursion): never deeper than mostSteps
void visit(Way &way) {
    for (const Item &item : way.pages[way.depth]->items) {
        if (item.kind() == ItemKind::Toggle) {
            add(item.toggle(), item.label());
        }
        if (item.kind() != ItemKind::Submenu || way.depth == FoundRow::mostSteps || !hasSameRows(item.page()) ||
            way.has(item.page())) {
            continue;
        }
        way.pages[++way.depth] = &item.page();
        visit(way);
        way.depth--;
    }
}

/* After all of them are known. */
void findMains(Switch &option) {
    for (int32_t i = 0; option.rule && i < ActiveName::mostMains; i++) {
        for (int32_t other = 0; option.rule->with[i] && other < used; other++) {
            if (sameText(switches[other].label, option.rule->with[i])) {
                option.with[i] = switches[other].value;
            }
        }
    }
}

} // namespace

void findSwitches() {
    used = 0;
    Way way = {.pages = {&menuDefinition.firstPage}, .depth = 0};
    visit(way);
    for (int32_t i = 0; i < used; i++) {
        findMains(switches[i]);
    }
}

void fillActive(ActiveList &list) {
    for (int32_t i = 0; i < used; i++) {
        if (!switches[i].isOn()) {
            continue;
        }
        if (list.count < ActiveList::mostNames) {
            list.names[list.count] = switches[i].name;
        }
        list.count++;
    }
}

int32_t switchCount() {
    return used;
}

} // namespace ol

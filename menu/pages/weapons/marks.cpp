#include "weapons/marks.hpp"

#include "people/model_list.hpp"

using namespace ol;

namespace {

constexpr float searchSeconds = 0.1F;  /* between two searches */
constexpr float learnSeconds = 2.0F;   /* until the same one is looked up again */
constexpr float checkSeconds = 0.1F;   /* between two looks for walls at the same one */

struct Near {
    uintptr_t object = 0;
    float distance = 0.0F;
};

/* The game's objects near the camera's picture, the nearest first. This costs no natives and no handles. */
class Crowd {
  public:
    static constexpr int32_t most = 48;

    static List<const Near> find(const Lens &lens, const Vec3 &center) {
        found_.clear();
        const Player player = Player::current();
        if (markRules.people) {
            look(EntityKind::Person, player.object(), lens, center);
        }
        if (markRules.vehicles) {
            look(EntityKind::Vehicle, player.vehicle().object(), lens, center);
        }
        return found_;
    }

  private:
    static void look(EntityKind kind, uintptr_t own, const Lens &lens, const Vec3 &center) {
        const auto reach = static_cast<float>(markRules.reach);
        for (const uintptr_t object : EntityList(kind)) {
            if (object == own) {
                continue;
            }
            const Vec3 place = objectPosition(object);
            const float distance = place.distance(center);
            if (distance <= reach && isInPicture(lens, place)) {
                add({.object = object, .distance = distance});
            }
        }
    }

    /* With some room beside it, for those who come into it before the next search. */
    static bool isInPicture(const Lens &lens, const Vec3 &place) {
        constexpr float edge = 0.25F; /* of the screen */
        constexpr float size = 3.0F;  /* metres: of a car whose middle is not in the picture */
        ScreenPoint point;
        const float depth = lens.depthOf(place);
        if (depth <= 0.5F || !lens.work(place, point)) {
            return false;
        }
        const float room = edge + lens.heightOf(size, depth);
        return point.x > -room && point.x < 1.0F + room && point.y > -room && point.y < 1.0F + room;
    }

    static void add(const Near &one) {
        int32_t index = found_.size();
        while (index > 0 && found_[index - 1].distance > one.distance) {
            index--;
        }
        if (found_.isFull()) {
            if (index == found_.size()) {
                return;
            }
            found_.remove(found_.size() - 1);
        }
        found_.insert(index, one);
    }

    static inline FixedList<Near, most> found_;
};

const char *nameOfModel(uint64_t model) {
    for (const CatalogGroup &group : modelGroups) {
        for (const CatalogEntry &entry : group.entries) {
            if (entry.id == model) {
                return entry.name;
            }
        }
    }
    return nullptr;
}

/* The group decides, as the game has no other sign for it. */
void learnKind(Mark &mark, const Person &person) {
    if (person.isAnimal()) {
        mark.kind = MarkKind::Animal;
        mark.kindName = "Animal";
        return;
    }
    const PersonGroup group = groupOf(person);
    const Opinion opinion = opinionOf(group);
    const bool isPolice = group == PersonGroup::Police || group == PersonGroup::PoliceOfPlayer;
    if (group == PersonGroup::Player) {
        mark.kind = MarkKind::Friend;
        mark.kindName = "Bodyguard";
    } else if (isPolice || group == PersonGroup::Military) {
        mark.kind = MarkKind::Police;
        mark.kindName = isPolice ? "Police" : "Military";
    } else if (opinion == Opinion::Hate || group == PersonGroup::Zombies || group == PersonGroup::HatesPlayer) {
        mark.kind = MarkKind::Enemy;
        mark.kindName = "Enemy";
    } else if (opinion == Opinion::Dislike) {
        mark.kind = MarkKind::Gang;
        mark.kindName = "Gang";
    } else if (opinion == Opinion::Like || opinion == Opinion::Respect) {
        mark.kind = MarkKind::Friend;
        mark.kindName = "Friend";
    } else {
        mark.kind = MarkKind::Person;
        mark.kindName = "Civilian";
    }
}

int32_t ridersIn(const Vehicle &vehicle) {
    const int32_t seats = vehicle.seatCount();
    int32_t riders = 0;
    for (int32_t i = 0; i < seats; i++) {
        riders += vehicle.isSeatFree(seats::driver + i) ? 0 : 1;
    }
    return riders;
}

/* What does not change much. */
void learn(Mark &mark) {
    mark.unlearned = 0.0F;
    if (const Vehicle vehicle = mark.entity.asVehicle()) {
        mark.kind = MarkKind::Vehicle;
        mark.bounds = boundsOf(vehicle);
        mark.riders = ridersIn(vehicle);
        return;
    }
    const Person person = mark.entity.asPerson();
    learnKind(mark, person);
    mark.isOut = person.isOut();
    mark.isInVehicle = static_cast<bool>(person.vehicle());
    mark.health = person.health();
    mark.isAlive = mark.health > 0;
    if (mark.name == nullptr) {
        mark.name = nameOfModel(person.model());
    }
    if (mark.kind == MarkKind::Animal) {
        mark.bounds = boundsOf(person);
    }
    if (markRules.health) {
        mark.mostHealth = person.maxHealth();
    }
}

bool facesPlayer(const Mark &mark) {
    constexpr float leastCosine = 0.85F;
    const Vec3 way = objectPosition(Player::current().object()) - mark.pose.place;
    return way.normalized().dot(mark.pose.forward) > leastCosine;
}

} // namespace

MarkRules markRules;

bool Mark::isWanted() const {
    if (object == 0 || (markRules.onlySeen && isHidden())) {
        return false;
    }
    if (isVehicle()) {
        return markRules.vehicles;
    }
    return markRules.people && isOut && (markRules.animals || kind != MarkKind::Animal) &&
           (markRules.dead || isAlive) && (markRules.inVehicles || !isInVehicle);
}

void MarkList::clear() {
    marks_.clear();
    untilSearch_ = 0.0F;
}

void MarkList::update(const Lens &lens, const Vec3 &center, float seconds) {
    untilSearch_ -= seconds;
    if (untilSearch_ <= 0.0F) {
        untilSearch_ = searchSeconds;
        search(lens, center);
    }
    move(center, seconds);
    learnNext();
    if (markRules.onlySeen || markRules.dimsHidden) {
        lookForWalls(lens);
    }
}

/* Those who were in the list before keep what is known about them. Only a few new ones each time, as each costs some
 * natives. */
void MarkList::search(const Lens &lens, const Vec3 &center) {
    constexpr int32_t mostNew = 6;
    static Marks before; /* too large for the stack of a script */
    before = marks_;
    marks_.clear();
    int32_t added = 0;
    for (const Near &one : Crowd::find(lens, center)) {
        const Mark *known = nullptr;
        for (const Mark &mark : before) {
            if (mark.object == one.object && mark.entity.object() == one.object) {
                known = &mark;
                break;
            }
        }
        if (known != nullptr) {
            marks_.add(*known);
            continue;
        }
        if (added == mostNew) {
            continue;
        }
        added++;
        Mark mark = {
            .entity = Entity::of(one.object),
            .object = one.object,
            .unchecked = Mark::never,
            .unseen = Mark::never,
            .quiet = Mark::never,
        };
        if (mark.entity.handle()) {
            learn(mark);
            marks_.add(mark);
        }
    }
}

void MarkList::move(const Vec3 &center, float seconds) {
    constexpr uint32_t healthFrames = 3; /* the bar may be late by that much, the place may not */
    constexpr float angryEnough = 5.0F;  /* seconds: they stay an enemy for longer than this */
    constexpr uint32_t restFrames = 4;   /* for those who are too many to be shown */
    int32_t wanted = 0;
    for (Mark &mark : marks_) {
        mark.object = mark.entity.object();
        if (mark.object == 0) {
            continue; /* the next search leaves it out */
        }
        mark.pose = Pose::of(mark.object);
        mark.distance = mark.pose.place.distance(center);
        mark.unlearned += seconds;
        mark.unchecked += seconds;
        mark.unmeasured += seconds;
        mark.unseen += seconds;
        mark.quiet += seconds;
        if (!mark.isWanted()) {
            continue;
        }
        const uint32_t turn = frameNumber() + static_cast<uint32_t>(wanted++);
        if (mark.isVehicle()) {
            continue;
        }
        if (turn % healthFrames == 0) {
            mark.health = mark.entity.health();
            mark.isAlive = mark.health > 0;
        }
        if (mark.quiet < angryEnough || (wanted > markRules.most && turn % restFrames != 0)) {
            continue;
        }
        const bool canTurnAgainst = mark.kind == MarkKind::Person || mark.kind == MarkKind::Gang;
        if (!canTurnAgainst || !mark.isAlive || !menu::natives::pedShooting.isKnown()) {
            continue;
        }
        const bool shoots = (menu::natives::pedShooting.call<uint32_t>(mark.entity) & 1U) != 0;
        if (shoots && facesPlayer(mark)) {
            mark.quiet = 0.0F;
        }
    }
}

/* One in a frame, who waited the longest. */
void MarkList::learnNext() {
    Mark *next = nullptr;
    for (Mark &mark : marks_) {
        if (mark.object != 0 && mark.unlearned >= learnSeconds && (next == nullptr || mark.unlearned > next->unlearned)) {
            next = &mark;
        }
    }
    if (next != nullptr) {
        learn(*next);
    }
    learnNextBones();
}

/* The same for the numbers of the bones, which take 15 natives. Only the nearest need them. */
void MarkList::learnNextBones() {
    constexpr float boneSeconds = 8.0F;
    int32_t left = markRules.skeletons;
    Mark *next = nullptr;
    for (Mark &mark : marks_) {
        if (left == 0) {
            break;
        }
        if (mark.isVehicle() || mark.kind == MarkKind::Animal || !mark.isWanted()) {
            continue;
        }
        left--;
        if (!mark.skeleton.isKnown()) {
            next = &mark;
            break; /* the nearest first */
        }
        if (mark.unmeasured >= boneSeconds && (next == nullptr || mark.unmeasured > next->unmeasured)) {
            next = &mark;
        }
    }
    if (next != nullptr) {
        next->skeleton.learn(next->entity);
        next->unmeasured = 0.0F;
    }
}

/* From the camera, as the point is what is in the picture. */
void MarkList::lookForWalls(const Lens &lens) {
    constexpr int32_t checksPerFrame = 3;
    constexpr float nearEnough = 1.0F;       /* metres */
    constexpr Vec3 toChest = {.z = 0.4F};
    const Player player = Player::current();
    const Vehicle own = player.vehicle();
    const Entity ignored = own ? Entity(own) : Entity(player);
    for (int32_t i = 0; i < checksPerFrame; i++) {
        Mark *next = nullptr;
        for (Mark &mark : marks_) {
            if (mark.object != 0 && mark.unchecked >= checkSeconds && (next == nullptr || mark.unchecked > next->unchecked)) {
                next = &mark;
            }
        }
        if (next == nullptr) {
            return;
        }
        next->unchecked = 0.0F;
        const Vec3 point = next->pose.place + (next->isVehicle() ? Vec3{} : toChest);
        RayEnd end;
        if (!castRay(lens.camera(), point, RayKind::Solid, ignored, end)) {
            continue;
        }
        const bool isIt = end.entity && (end.entity == next->entity ||
                                         (next->isInVehicle && end.entity == Entity(next->entity.asPerson().vehicle())));
        if (!end.hit || isIt || end.position.distance(point) < nearEnough) {
            next->unseen = 0.0F;
        }
    }
}

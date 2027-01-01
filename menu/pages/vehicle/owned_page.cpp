#include "vehicle/owned_page.hpp"

#include "common/common.hpp"
#include "teleport/place_search.hpp"
#include "teleport/travel.hpp"
#include "vehicle/own_for_good.hpp"
#include "vehicle/fetch.hpp"
#include "vehicle/vehicle.hpp"

using namespace ol;

/* From OpenLeonidaMenu (MIT): the page of the game's garage. */

namespace {

using owned::Car;
using owned::Mark;

/* --- Bringing one that is near enough to be in the world ------------------------------------------ */

/* The same car stays the same car: it is only moved. Should it not stay at the new place, such as when it falls through
 * a floor, it goes back to where it was. */
struct Move {
    Vehicle vehicle; /* none while nothing moves */
    Vec3 from;
    Vec3 to;
    uint32_t since = 0; /* a paced frame */
};

Move moving;

constexpr auto moveNeeds = listOf<natives::entityMove, natives::vehicleOnGround, Entity::velocityNeeds, rayNeeds>;

void putBack() {
    moving.vehicle.setVelocity({});
    moving.vehicle.setPosition(moving.from);
    moving = {};
    log("owned: it did not stay there, so it went back");
    showHelp("It did not stay here, so it is back where it was. Try a more open place.");
}

void watchMove() {
    constexpr uint32_t patience = 60; /* frames */
    constexpr float reach = 12.0F;    /* metres: it may roll or be pushed */
    constexpr float deepest = 5.0F;
    if (!moving.vehicle) {
        return;
    }
    const Vec3 now = moving.vehicle.position();
    if (moving.vehicle == currentVehicle()) {
        moving = {};
    } else if (now.z < moving.to.z - deepest || now.distance(moving.to) > reach) {
        putBack();
    } else if (pacedFrames() - moving.since > patience) {
        moving = {};
    }
}

void bringHere(const Vehicle &vehicle) {
    Vec3 place;
    if (vehicle == currentVehicle()) {
        showHelp("You are in it.");
    } else if (isMissionOn()) {
        showHelp("Not during a mission: it may need the car.");
    } else if (!areKnown(needs<moveNeeds>)) {
        showHelp("This version of the game cannot do that yet.");
    } else if (areKnown(needs<Vehicle::seatNeeds>) && !vehicle.isSeatFree(seats::driver)) {
        showHelp("Somebody sits at the wheel. It stays where it is.");
    } else if (!findFreeSpace(static_cast<VehicleModel>(vehicle.model()), place)) {
        showHelp("There is no room for it here. Go to a more open place.");
    } else {
        moving = {.vehicle = vehicle, .from = vehicle.position(), .to = place, .since = pacedFrames()};
        log("owned: moves a car to the player");
        vehicle.setVelocity({});
        vehicle.setPosition(place);
        vehicle.putOnGround();
    }
}

/* --- Having the game bring one -------------------------------------------------------------------- */

owned::ScriptSearch search;

/* The game does it, as after a call with the phone. This only asks for it, then looks whether it begins. */
class Delivery {
  public:
    void order(const Car &car) {
        const VehicleInfo *const info = owned::infoOf(car);
        if (step_ != Step::None) {
            showHelp("Wait for the last car.");
        } else if (info == nullptr) {
            showHelp("The menu does not know this model.");
        } else if (isMissionOn()) {
            showHelp("Not during a mission.");
        } else {
            car_ = car;
            next(Step::Find);
            if (search.delivery() == 0 && !search.isRunning()) {
                search.start();
            }
        }
    }

    void update() {
        if (step_ == Step::Find) {
            send();
        } else if (step_ == Step::Wait) {
            lookForIt();
        }
    }

    void forget() { step_ = Step::None; }

  private:
    enum class Step : uint8_t { None, Find, Wait };

    void next(Step step) {
        step_ = step;
        since_ = pacedFrames();
    }

    void end(const char *text) {
        step_ = Step::None;
        showHelp(text);
    }

    void send() {
        const uintptr_t script = search.delivery();
        if (script == 0) {
            if (!search.isRunning()) {
                log("owned: no script that delivers");
                end("The game's delivery is not there right now. Nothing was changed.");
            }
            return;
        }
        const owned::DeliveryState state = owned::deliveryState(script);
        if (state.isBusy) {
            end("Another car is on its way. Wait a moment.");
            return;
        }
        freeOnes_ = state.freeOnes;
        writeLog("owned: orders ", state);
        owned::sendOrder(car_, owned::infoOf(car_)->model);
        next(Step::Wait);
    }

    void lookForIt() {
        constexpr uint32_t patience = 300; /* frames */
        const uintptr_t script = search.delivery();
        const owned::DeliveryState state = script != 0 ? owned::deliveryState(script) : owned::DeliveryState();
        if (state.isBusy || state.freeOnes > freeOnes_ || hasLeftGarage()) {
            writeLog("owned: on its way ", state);
            end("It is on its way, to a street near you. Look at the map.");
        } else if (pacedFrames() - since_ > patience) {
            writeLog("owned: NOT taken ", state);
            end("The game did not take the order. The car is still where it was.");
        }
    }

    [[nodiscard]] bool hasLeftGarage() const {
        static owned::Cars cars;
        if (!car_.isInGarage || !owned::readCars(cars)) {
            return false;
        }
        // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
        for (const Car &car : cars) {
            if (car.id == car_.id && !car.isInGarage) {
                return true;
            }
        }
        return false;
    }

    void writeLog(const char *what, const owned::DeliveryState &state) const {
        char text[160];
        TextWriter(text).append(what, owned::infoOf(car_)->englishName, car_.isInGarage ? ", in the garage" : ", outside",
                                car_.user == 0 ? ", nobody's" : car_.user == owned::lucia ? ", Lucia's" : ", Jason's",
                                state.isBusy ? ", busy" : ", not busy", ", free ones ",
                                static_cast<int32_t>(state.freeOnes));
        log(text);
    }

    Step step_ = Step::None;
    uint32_t since_ = 0;
    uint32_t freeOnes_ = 0;
    Car car_;
};

Delivery delivery;

/* --- Those on the map ---------------------------------------------------------------------------- */

enum Way : int32_t { Bring, GoTo };
constexpr const char *wayNames[] = {"Bring it", "Go to it", nullptr};

struct MarkedCar {
    Mark mark;
    Car car; /* with id 0 while the scripts did not say which one it is */
    int32_t way = Bring;
    char label[64] = "";
};

constexpr int32_t mostMarked = 16;
constexpr int32_t mostRows = 9 + mostMarked + Car::most;

FixedList<MarkedCar, mostMarked> marked;
owned::Cars cars; /* all of them */
FixedList<Item, mostRows> rows;
bool isReadable; /* what the last look found */
int32_t searchesLeft; /* a car that was just brought is known to the scripts some time later */

void fillRows();

const Car *carWith(uint32_t id) {
    for (const Car &car : cars) {
        if (id != 0 && car.id == id) {
            return &car;
        }
    }
    return nullptr;
}

bool isOneOfTheirs(const VehicleInfo *info) {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const Car &car : cars) {
        if (info != nullptr && car.nameKey == info->textKey) {
            return true;
        }
    }
    return false;
}

/* The one right at the mark, or none while it is too far away to be in the world. */
Vehicle inWorld(const MarkedCar &one) {
    constexpr float reach = 4.0F; /* metres */
    constexpr float reachOfUnknown = 1.5F;
    const VehicleInfo *const info = owned::infoOf(one.car);
    float closest = reach * reach;
    uintptr_t found = 0;
    for (const uintptr_t object : EntityList(EntityKind::Vehicle)) {
        const float distance = one.mark.position.distanceSquared(objectPosition(object));
        const uint64_t model = distance <= closest ? modelOf(object) : 0;
        const bool canBeIt = info ? model == static_cast<uint64_t>(info->model)
                                  : distance <= reachOfUnknown * reachOfUnknown ||
                                        (distance <= closest && isOneOfTheirs(ol::infoOf(static_cast<VehicleModel>(model))));
        if (distance <= closest && canBeIt) {
            closest = distance;
            found = object;
        }
    }
    return found != 0 ? Entity::of(found).asVehicle() : Vehicle();
}

/* A car that was moved has another mark than before. */
bool findAgain(MarkedCar &chosen) {
    static owned::Marks marks;
    owned::readMarks(marks);
    for (const Mark &mark : marks) {
        if (mark.number == chosen.mark.number) {
            chosen.mark = mark;
            return true;
        }
    }
    return false;
}

void goTo(const MarkedCar &chosen) {
    constexpr Vec3 beside = {.x = 3.0F};
    constexpr Vec3 besideWithCar = {.x = 7.0F};
    if (const Vehicle mine = currentVehicle(); mine && mine == inWorld(chosen)) {
        showHelp("You are in it.");
        return;
    }
    places::go(chosen.mark.position + (currentVehicle() ? besideWithCar : beside) + places::standing, Arrival::OnFloor);
}

void bring(const MarkedCar &chosen) {
    if (const Vehicle vehicle = inWorld(chosen)) {
        bringHere(vehicle);
    } else if (owned::infoOf(chosen.car) != nullptr && areKnown(needs<owned::orderNeeds>)) {
        delivery.order(chosen.car);
    } else {
        fetch::start(chosen.mark.number, chosen.mark.position);
    }
}

void use(const Item &row) {
    MarkedCar chosen = row.context<MarkedCar>(); /* a copy, as the rows may be made anew */
    if (fetch::isOn()) {
        fetch::cancel();
    } else if (Player::isTeleporting()) {
        showHelp("Wait until you are there.");
    } else if (!findAgain(chosen)) {
        fillRows();
        showHelp("It has moved. Choose it again.");
    } else if (chosen.way == GoTo) {
        goTo(chosen);
    } else {
        bring(chosen);
    }
}

void writeName(TextWriter &out, const Car &car) {
    const char *const name = owned::nameOf(car);
    out.append(name ? name : "A car", car.user == owned::lucia ? " (Lucia)" : car.user == owned::jason ? " (Jason)" : "");
}

/* Of the one that is or was seen at the mark, or nullptr. */
const VehicleInfo *seenModel(const MarkedCar &one) {
    if (const Vehicle vehicle = inWorld(one)) {
        const VehicleInfo *const info = ol::infoOf(static_cast<VehicleModel>(vehicle.model()));
        if (!isOneOfTheirs(info)) {
            return info;
        }
        owned::rememberSeen(one.mark.number, info->textKey);
    }
    return owned::infoOf({.nameKey = owned::seenAt(one.mark.number)});
}

/* The only car of that model that they have outside, or else in a garage. nullptr when there are more. */
const Car *onlyCarOf(const VehicleInfo &info) {
    constexpr bool outsideFirst[] = {false, true};
    for (const bool inGarage : outsideFirst) {
        const Car *found = nullptr;
        int32_t count = 0;
        for (const Car &car : cars) {
            if (car.isInGarage == inGarage && car.nameKey == info.textKey) {
                found = &car;
                count++;
            }
        }
        if (count > 0) {
            return count == 1 ? found : nullptr;
        }
    }
    return nullptr;
}

/* The one with this car, or nullptr. */
MarkedCar *markOf(const Car &car) {
    for (MarkedCar &one : marked) {
        if (one.car.id == car.id) {
            return &one;
        }
    }
    return nullptr;
}

bool isOnMap(const Car &car) {
    return markOf(car) != nullptr;
}

/* Then a mark without a name is not one of these, whatever was seen there. */
bool areAllOnMap(const VehicleInfo &info) {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const Car &car : cars) {
        if (car.nameKey == info.textKey && !isOnMap(car)) {
            return false;
        }
    }
    return true;
}

void writeLabel(MarkedCar &one) {
    TextWriter label(one.label);
    if (one.car.id != 0) {
        writeName(label, one.car);
    } else {
        const VehicleInfo *info = seenModel(one);
        if (info != nullptr && isOneOfTheirs(info) && areAllOnMap(*info)) {
            info = nullptr;
        }
        label.append(info ? ol::nameOf(*info) : "A car of theirs");
    }
    label.append(", ", static_cast<int32_t>(Player::current().position().distance(one.mark.position)), " m");
}

/* --- The page ------------------------------------------------------------------------------------- */

/* From the mark to the car in the world, squared, or a very large number when it is not in the world. */
float distanceToReal(const MarkedCar &one) {
    const Vehicle vehicle = inWorld(one);
    return vehicle ? vehicle.position().distanceSquared(one.mark.position) : 1e12F;
}

/* Whether the first is more likely to be where the car is than the second, which has the same name. */
bool isBetter(const MarkedCar &first, const MarkedCar &second) {
    const float firstReal = distanceToReal(first);
    const float secondReal = distanceToReal(second);
    if (firstReal != secondReal) {
        return firstReal < secondReal;
    }
    return search.distanceSquared(first.car.id, first.mark.position) < search.distanceSquared(second.car.id, second.mark.position);
}

/* A car is in one place only, but several marks can be close to what the scripts say, such as in a shared car park, and
 * one that it has left keeps its name. The best one keeps it; a second mark at the very same place is no other car. */
void nameEachOnce() {
    constexpr float same = 1.0F; /* metres */
    for (int32_t i = 0; i < marked.size(); i++) {
        for (int32_t k = i + 1; k < marked.size();) {
            const uint32_t first = marked[i].car.id;
            const uint32_t second = marked[k].car.id;
            const bool isSamePlace = marked[k].mark.position.distanceSquared(marked[i].mark.position) < same * same;
            if (isSamePlace && (first == second || first == 0 || second == 0)) {
                if (first == 0) {
                    marked[i].car = marked[k].car;
                }
                marked.remove(k);
                continue;
            }
            if (first != 0 && first == second) {
                marked[isBetter(marked[k], marked[i]) ? i : k].car = Car();
            }
            k++;
        }
    }
}

/* The scripts did not say which car it is, but its model can tell. */
void nameSeenOnes() {
    for (MarkedCar &one : marked) {
        const VehicleInfo *const info = one.car.id == 0 ? seenModel(one) : nullptr;
        const Car *const car = info ? onlyCarOf(*info) : nullptr;
        if (car == nullptr) {
            continue;
        }
        MarkedCar *const other = markOf(*car);
        if (other == nullptr) {
            one.car = *car;
        } else if (distanceToReal(one) < distanceToReal(*other)) { /* it is here, not there */
            one.car = *car;
            other->car = Car();
        }
    }
}

/* What Cross does must not change when the rows are made anew. */
void readAll() {
    static FixedList<MarkedCar, mostMarked> before;
    static owned::Marks marks;
    before = marked;
    marked.clear();
    isReadable = owned::readCars(cars) && owned::readMarks(marks);
    if (!isReadable) {
        cars.clear();
        return;
    }
    for (const Mark &mark : marks) {
        MarkedCar one = {.mark = mark};
        for (const MarkedCar &old : before) {
            if (old.mark.number == mark.number) {
                one.car = old.car;
                one.way = old.way;
            }
        }
        const Car *const known = carWith(one.car.id != 0 ? one.car.id : search.carAt(mark.position));
        one.car = known ? *known : Car();
        marked.add(one);
    }
    nameEachOnce();
    nameSeenOnes();
}

void callFor(const Item &row) {
    const Car car = row.context<Car>();
    if (fetch::isOn()) {
        fetch::cancel();
    } else {
        delivery.order(car);
    }
}

constexpr void nothing(TextWriter & /*out*/) {}

void addCar(const Car &car) {
    const VehicleInfo *const info = owned::infoOf(car);
    if (info == nullptr) {
        const char *const name = owned::nameOf(car);
        rows.add(Info(name ? name : "A car that the menu does not know", nothing));
        return;
    }
    rows.add(Action(ol::nameOf(*info), callFor)
                 .icon(iconOf(info->kind))
                 .with(&car)
                 .needs(needs<owned::orderNeeds>)
                 .about("Cross has it brought to a street near you for free, as when you call for it with the phone."));
}

void addThose(const char *title, bool inGarage, const char *none) {
    int32_t count = 0;
    for (const Car &car : cars) {
        if (car.isInGarage != inGarage || isOnMap(car)) {
            continue;
        }
        if (count++ == 0) {
            rows.add(Section(title));
        }
        addCar(car);
    }
    if (count == 0 && none != nullptr) {
        rows.add(Section(title));
        rows.add(Info(none, nothing));
    }
}

void fillRows() {
    readAll();
    rows.clear();
    if (!isReadable) {
        rows.add(Info("The game has no list of them right now", nothing));
        ownedPage.items = rows;
        return;
    }
    rows.add(Section("On the map"));
    if (marked.isEmpty()) {
        rows.add(Info("None is out right now", nothing));
    }
    for (MarkedCar &one : marked) {
        writeLabel(one);
        rows.add(Choice(one.label, one.way, wayNames)
                     .withoutPosition()
                     .onConfirm(use)
                     .with(&one)
                     .about("Left and right choose whether it comes to you or you go to it. Cross does it. One that is far away and "
                            "that the game does not name is fetched: you go there and come back in it."));
    }
    addThose("In their garage", true, "It is empty");
    if (!search.isRunning()) { /* before that, one of them may still turn out to be on the map */
        addThose("Neither there nor named on the map", false, nullptr);
    }
    for (const Item &row : ownForGoodRows) {
        rows.add(row);
    }
    ownedPage.items = rows;
}

void open(const Page & /*page*/) {
    constexpr int32_t searches = 3;
    marked.clear();
    searchesLeft = searches - 1;
    search.start();
    fillRows();
}

bool hasNameless() {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const MarkedCar &one : marked) {
        if (one.car.id == 0) {
            return true;
        }
    }
    return false;
}

/* Whether the page is on the screen. */
bool isShown() {
    const Item *const selected = selectedItem();
    return selected != nullptr && selected >= rows.begin() && selected < rows.end();
}

/* For the log, once the last search is over: what the game's list and the map have. */
void reportAll() {
    char text[192];
    for (const Car &car : cars) {
        TextWriter out(text);
        out.append("owned: car ").append(Hex{car.id}).append(", name ").append(Hex{car.nameKey}).append(" ");
        writeName(out, car);
        out.append(car.isInGarage ? ", in the garage" : ", outside", isOnMap(car) ? ", on the map" : "");
        log(text);
    }
    for (const MarkedCar &one : marked) {
        TextWriter(text)
            .append("owned: mark ")
            .append(Hex{one.mark.number})
            .append(" at ")
            .appendFixed(one.mark.position.x, 1)
            .append(", ")
            .appendFixed(one.mark.position.y, 1)
            .append(", car ")
            .append(Hex{one.car.id})
            .append(", row ", one.label);
        log(text);
    }
}

void reportNameless() {
    for (const MarkedCar &one : marked) {
        if (one.car.id == 0) {
            char text[128];
            TextWriter(text)
                .append("owned: no name for the car at ")
                .appendFixed(one.mark.position.x, 1)
                .append(", ")
                .appendFixed(one.mark.position.y, 1)
                .append("; places known ", search.places());
            log(text);
        }
    }
}

void refresh() {
    constexpr uint32_t framesBetween = 15;
    constexpr uint32_t framesBetweenSearches = 90;
    if (!isShown()) {
        return;
    }
    if (searchesLeft > 0 && !search.isRunning() && isEvery(framesBetweenSearches) && hasNameless()) {
        searchesLeft--;
        search.start();
    }
    if (isEvery(framesBetween)) {
        fillRows();
    }
    if (searchesLeft == 0 && !search.isRunning()) {
        searchesLeft = -1;
        reportNameless();
        reportAll();
    }
}

void frame() {
    search.update();
    delivery.update();
    watchMove();
    refresh();
}

/* What it knows is about the old world. */
void forget() {
    search.forget();
    owned::forgetSeen();
    delivery.forget();
    moving = {};
}

/* One of the last rows, which are about no car of the list. */
bool isForGood(const Item &row) {
    // NOLINTNEXTLINE(readability-use-anyofallof): there is no standard library here
    for (const Item &one : ownForGoodRows) {
        if (one.label() == row.label()) {
            return true;
        }
    }
    return false;
}

Texture pictureOf(const Item &row) {
    const VehicleInfo *info = nullptr;
    if (row.kind() == ItemKind::Choice) {
        const auto &one = row.context<MarkedCar>();
        info = owned::infoOf(one.car.id != 0 ? one.car : Car{.nameKey = owned::seenAt(one.mark.number)});
    } else if (row.kind() == ItemKind::Action && !isForGood(row)) {
        info = owned::infoOf(row.context<Car>());
    }
    return info ? info->picture : Texture{};
}

constexpr Events events = {.playEnded = forget};

} // namespace

Page ownedPage = {.title = "Cars they own", .opened = open, .picture = pictureOf};

const Feature ownedFeature = {.init = forget, .frame = frame, .events = &events, .stop = forget};

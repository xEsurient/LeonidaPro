#include "vehicle/garage.hpp"

#include "common/numbered_keys.hpp"
#include "common/second_press.hpp"
#include "vehicle/vehicle.hpp"

using namespace ol;

namespace {

constexpr IntRange banks = {.min = 1, .max = 10, .step = 1, .initial = 1};
constexpr IntRange slots = {.min = 1, .max = 10, .step = 1, .initial = 1};

int32_t bank;
int32_t slot;
constexpr int32_t mostCars = banks.max * slots.max;

/* A saved vehicle and all that it wears, as numbers for the settings: the two halves of its model, then the parts. Most
 * vehicles have far fewer parts than there may be, so all of them share the room. */
constexpr int32_t partsStart = 2;
constexpr int32_t mostNumbers = partsStart + mostWornParts;
uint32_t numberRoom[NumberLists::mostKept];
uint16_t numberCounts[mostCars];
constexpr NumberLists carNumbers(numberRoom, numberCounts, mostNumbers);

/* The rest of what is kept of it. */
struct SavedCar {
    char name[33] = {};
    HandlingPreset tune;
};

SavedCar cars[mostCars];

int32_t chosenIndex() {
    return ((bank - 1) * slots.max) + slot - 1;
}

VehicleModel modelOf(int32_t index) {
    const List<const uint32_t> numbers = carNumbers.at(index);
    const uint64_t low = numbers.size() > 0 ? numbers[0] : 0;
    const uint64_t high = numbers.size() > 1 ? numbers[1] : 0;
    return static_cast<VehicleModel>((high << 32U) | low);
}

bool isEmpty(int32_t index) {
    return modelOf(index) == VehicleModel::None;
}

void clear(int32_t index) {
    cars[index] = {};
    carNumbers.clear(index);
}

/* Returns false when there is no room. All stays as it was then. */
bool write(int32_t index, const Vehicle &vehicle, uint64_t model) {
    VehiclePart room[mostWornParts];
    uint32_t numbers[mostNumbers] = {static_cast<uint32_t>(model), static_cast<uint32_t>(model >> 32U)};
    int32_t used = partsStart;
    for (const VehiclePart &part : vehicle.parts(room)) {
        numbers[used++] = part.id;
    }
    if (!carNumbers.set(index, {numbers, used})) {
        return false;
    }
    cars[index] = {.tune = captureHandling(vehicle)};
    return true;
}

List<VehiclePart> partsOfCar(int32_t index, List<VehiclePart> room) {
    const List<const uint32_t> numbers = carNumbers.at(index);
    int32_t used = 0;
    for (int32_t i = partsStart; i < numbers.size(); i++) {
        if (const VehiclePart part = partOf(numbers[i])) {
            room[used++] = part;
        }
    }
    return {room.begin(), used};
}

/* One bit for each slot. */
class Favourites {
  public:
    [[nodiscard]] bool has(int32_t index) const { return (bits_[index / size] & bitOf(index)) != 0; }

    void set(int32_t index, bool isOne) {
        uint32_t &bits = bits_[index / size];
        bits = isOne ? bits | bitOf(index) : bits & ~bitOf(index);
    }

    constexpr List<uint32_t> numbers() { return bits_; }

  private:
    static constexpr int32_t size = 32;
    static constexpr uint32_t bitOf(int32_t index) { return 1U << static_cast<uint32_t>(index % size); }

    uint32_t bits_[(mostCars + size - 1) / size] = {};
};

Favourites favourites;

void writeChosen(TextWriter &out) {
    const char *const name = cars[chosenIndex()].name;
    const VehicleInfo *info = infoOf(modelOf(chosenIndex()));
    if (isEmpty(chosenIndex())) {
        out.append("Empty");
    } else if (name[0]) {
        out.append(name);
    } else {
        out.append(info ? nameOf(*info) : "A vehicle");
    }
}

/* Asks before the saved vehicle of the chosen slot goes. A second press only counts for the slot that was named,
 * and for the same row: the other one may have changed what is in it. */
class SlotQuestion {
  public:
    bool confirms(const char *what) {
        if (asked_ != chosenIndex() || what_ != what) {
            asked_ = chosenIndex();
            what_ = what;
            press_ = {};
        }
        char text[160];
        TextWriter out(text);
        out.append("Bank ", bank, ", slot ", slot, " has ");
        writeChosen(out);
        out.append(". Press again to ", what, " it.");
        return press_.confirms(text);
    }

  private:
    SecondPress press_;
    int32_t asked_ = -1; /* the slot */
    const char *what_ = nullptr;
};

SlotQuestion question;

constexpr const char *replaces = "replace";
constexpr const char *deletes = "delete";

void chooseSlot(int32_t index) {
    bank = (index / slots.max) + 1;
    slot = (index % slots.max) + 1;
}

/* Puts the vehicle in the chosen slot, without the name and the star of what was there. When the file has no room for it,
 * all stays as it was. */
bool keep(const Vehicle &vehicle, uint64_t model) {
    static uint32_t numbersBefore[mostNumbers];
    const int32_t index = chosenIndex();
    const List<const uint32_t> numbers = carNumbers.at(index);
    const int32_t sizeBefore = numbers.size();
    for (int32_t i = 0; i < sizeBefore; i++) {
        numbersBefore[i] = numbers[i];
    }
    const SavedCar before = cars[index];
    const bool wasFavourite = favourites.has(index);
    if (write(index, vehicle, model)) {
        favourites.set(index, false);
        if (doSettingsFit()) {
            return true;
        }
        static_cast<void>(carNumbers.set(index, {numbersBefore, sizeBefore})); /* it was there, so it fits */
        cars[index] = before;
        favourites.set(index, wasFavourite);
    }
    showHelp(settingsAreFull);
    return false;
}

void saveInFreeSlot(const Vehicle &vehicle, uint64_t model) {
    const int32_t start = chosenIndex();
    for (int32_t i = 0; i < mostCars; i++) {
        const int32_t index = (start + i) % mostCars;
        if (!isEmpty(index)) {
            continue;
        }
        chooseSlot(index);
        if (keep(vehicle, model)) {
            char text[80];
            TextWriter(text).append("Vehicle saved in bank ", bank, ", slot ", slot, ".");
            showHelp(text);
        } else {
            chooseSlot(start);
        }
        return;
    }
    showHelp("All 100 slots are full. Nothing saved.");
}

void save(bool findFree) {
    const Vehicle vehicle = Player::current().lastVehicle();
    if (!vehicle) {
        showHelp("Get in a vehicle first.");
        return;
    }
    const uint64_t model = vehicle.model();
    if (model == 0) {
        question = {};
        showHelp("Cannot read the vehicle model. Nothing saved.");
        return;
    }
    if (findFree) {
        question = {};
        saveInFreeSlot(vehicle, model);
    } else if ((isEmpty(chosenIndex()) || question.confirms(replaces)) && keep(vehicle, model)) {
        showHelp("Vehicle saved.");
    }
}

void spawn() {
    static VehiclePart room[mostWornParts];
    const int32_t index = chosenIndex();
    if (isEmpty(index)) {
        showHelp("This slot is empty.");
    } else {
        spawnVehicle(modelOf(index), partsOfCar(index, room), {}, cars[index].tune);
    }
}

/* The quick wheel can use this row too, where nothing shows which slot it is. */
void clearChosen() {
    if (isEmpty(chosenIndex())) {
        showHelp("This slot is empty.");
    } else if (question.confirms(deletes)) {
        clear(chosenIndex());
        favourites.set(chosenIndex(), false);
        showHelp("The slot is empty now.");
    }
}

void renameCar() {
    static int32_t editing = -1; /* the slot */
    if (isEmpty(chosenIndex())) {
        showHelp("Save a vehicle here first.");
        return;
    }
    if (!typeText("Garage name (blank to reset)", cars[chosenIndex()].name, [](const char *text) {
            question = {};
            if (editing < 0 || isEmpty(editing)) {
                return;
            }
            char(&kept)[sizeof SavedCar::name] = cars[editing].name;
            while (*text == ' ') {
                text++;
            }
            char name[sizeof kept];
            copyText(name, text);
            for (char &letter : name) {
                if (letter == '~' || letter == '<' || letter == '>') {
                    letter = ' ';
                }
            }
            size_t used = textLength(name);
            while (used && name[used - 1] == ' ') {
                name[--used] = 0;
            }
            char before[sizeof kept];
            copyText(before, kept);
            copyText(kept, name);
            if (!doSettingsFit()) {
                copyText(kept, before);
                showHelp(settingsAreFull);
            }
        })) {
        showHelp("The keyboard cannot open now.");
        return;
    }
    editing = chosenIndex();
}

void toggleFavourite() {
    if (isEmpty(chosenIndex())) {
        showHelp("Save a vehicle here first.");
        return;
    }
    const bool isOne = !favourites.has(chosenIndex());
    favourites.set(chosenIndex(), isOne);
    showHelp(isOne ? "Added to favourites." : "Removed from favourites.");
}

/* --- The saved vehicles by name ----------------------------------------------------------------- */

constexpr int32_t labelSize = 64;
static_assert(mostCars <= longList::mostRows && mostCars * labelSize <= longList::textRoom);

void pickSaved(const Item &item) {
    const auto index = static_cast<int32_t>(&item.context<SavedCar>() - cars);
    chooseSlot(index);
    requestBack();
}

void spawnFavourite(const Item &item) {
    const auto index = static_cast<int32_t>(&item.context<SavedCar>() - cars);
    if (isEmpty(index) || !favourites.has(index)) {
        showHelp("This vehicle is no longer a favourite.");
        return;
    }
    chooseSlot(index);
    spawn();
}

extern Page savedPage;
extern Page favouritesPage;

void openSaved(const Page &page) {
    const bool onlyFavourites = &page == &favouritesPage;
    int32_t used = 0;
    longList::take(cars);
    for (int32_t i = 0; i < mostCars; i++) {
        if (isEmpty(i) || (onlyFavourites && !favourites.has(i))) {
            continue;
        }
        const VehicleInfo *const info = infoOf(modelOf(i));
        char *const label = &longList::texts[used * labelSize];
        TextWriter(label, labelSize)
            .append("Bank ", (i / slots.max) + 1, ", slot ", (i % slots.max) + 1, ": ",
                    cars[i].name[0] ? cars[i].name
                    : info          ? nameOf(*info)
                                    : "A vehicle");
        longList::rows[used] = Action(label, onlyFavourites ? spawnFavourite : pickSaved).with(&cars[i]);
        used++;
    }
    if (used == 0) {
        longList::rows[used++] =
            Info(onlyFavourites ? "No favourites yet" : "Nothing is saved yet", [](TextWriter & /*out*/) {});
    }
    (onlyFavourites ? favouritesPage : savedPage).items = {longList::rows, used};
}

Page favouritesPage = {.title = "Garage favourites", .opened = openSaved, .usesLongList = true};
Page savedPage = {.title = "Saved vehicles", .opened = openSaved, .usesLongList = true};

/* --- Settings -------------------------------------------------------------------------------- */

constexpr NumberedKeys<mostCars> keys("garage");
constexpr NumberedKeys<mostCars> names("car_name");
constexpr NumberedKeys<mostCars> tunes("car_tune");

template <typename T, T... i> struct Settings {
    // NOLINTNEXTLINE(readability-identifier-naming): a constant, which the linter does not see in a template
    static constexpr Setting table[] = {
        {"garage_bank", bank, banks},
        {"garage_slot", slot, slots},
        {keys.text[i], carNumbers, i}...,
        {names.text[i], cars[i].name}...,
        {tunes.text[i], List<uint32_t>(cars[i].tune.data)}...,
        {"garage_favourites", favourites.numbers()},
    };
};

using AllSettings = __make_integer_seq<Settings, int32_t, mostCars>;

constexpr Item items[] = {
    Submenu("Favourites", favouritesPage)
        .needs(needs<vehicleNeeds, Vehicle::partNeeds>)
        .about("Choose one to get it at once."),
    Submenu("Saved vehicles", savedPage).about("Choose one by its name. That only sets the bank and slot below."),
    Action("Save in a free slot", [] { save(true); })
        .needs(needs<Vehicle::partNeeds>)
        .about("Saves the vehicle you are in, in the next free slot from the one below on. Never replaces another one."),
    Section("One slot (10 banks of 10)"),
    Number("Garage bank", bank, banks).about("10 banks with 10 slots each: room for 100 vehicles."),
    Number("Garage slot", slot, slots),
    Info("In this slot", writeChosen),
    Action("Get the vehicle in this slot", spawn).id("spawn_saved_car").needs(needs<vehicleNeeds, Vehicle::partNeeds>),
    Action("Save my vehicle in this slot", [] { save(false); })
        .id("save_current_car_here")
        .needs(needs<Vehicle::partNeeds>)
        .about("Saves parts, paint, stance and handling. What was in the slot goes, with its name and favourite."),
    Action("Give it a name", renameCar).id("rename_saved_vehicle").needs(needs<typingNeeds>).about("Leave it empty for the name of the model."),
    Info("Favourite", [](TextWriter &out) { out.append(favourites.has(chosenIndex()) ? "Yes" : "No"); }),
    Action("Add or remove favourite", toggleFavourite),
    Action("Clear this slot", clearChosen).about("Asks once more before it deletes the saved vehicle."),
};

} // namespace

const Feature garageFeature = {.settings = AllSettings::table};

const Page garagePage = {.title = "Garage", .items = items};

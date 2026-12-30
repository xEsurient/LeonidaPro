#include "vehicle/garage.hpp"

#include "common/numbered_keys.hpp"
#include "common/second_press.hpp"
#include "vehicle/vehicle.hpp"

using namespace ol;

namespace {

/* A vehicle and all that it wears, as numbers for the settings: the two halves of its model, then the parts. */
class SavedCar {
  public:
    static constexpr int32_t partsStart = 2;

    char name[33] = {};
    HandlingPreset tune;

    constexpr List<uint32_t> numbers() { return numbers_; }

    [[nodiscard]] bool isEmpty() const { return model() == VehicleModel::None; }

    [[nodiscard]] VehicleModel model() const {
        return static_cast<VehicleModel>((uint64_t{numbers_[1]} << 32U) | numbers_[0]);
    }

    void clear() {
        name[0] = '\0';
        tune = {};
        for (uint32_t &number : numbers_) {
            number = 0;
        }
    }

    void save(const Vehicle &vehicle, uint64_t model) {
        VehiclePart room[mostWornParts];
        clear();
        tune = captureHandling(vehicle);
        numbers_[0] = static_cast<uint32_t>(model);
        numbers_[1] = static_cast<uint32_t>(model >> 32U);
        int32_t used = partsStart;
        for (const VehiclePart &part : vehicle.parts(room)) {
            numbers_[used++] = part.id;
        }
    }

    [[nodiscard]] List<VehiclePart> parts(List<VehiclePart> room) const {
        int32_t used = 0;
        for (int32_t i = partsStart; i < count(numbers_); i++) {
            if (const VehiclePart part = partOf(numbers_[i])) {
                room[used++] = part;
            }
        }
        return {room.begin(), used};
    }

  private:
    uint32_t numbers_[partsStart + mostWornParts] = {};
};

constexpr IntRange banks = {.min = 1, .max = 10, .step = 1, .initial = 1};
constexpr IntRange slots = {.min = 1, .max = 10, .step = 1, .initial = 1};

int32_t bank;
int32_t slot;
SavedCar cars[banks.max * slots.max];

int32_t chosenIndex() {
    return ((bank - 1) * slots.max) + slot - 1;
}

SavedCar &chosen() {
    return cars[chosenIndex()];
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

    uint32_t bits_[(count(cars) + size - 1) / size] = {};
};

Favourites favourites;

void writeChosen(TextWriter &out) {
    const SavedCar &car = chosen();
    const VehicleInfo *info = infoOf(car.model());
    if (car.isEmpty()) {
        out.append("Empty");
    } else if (car.name[0]) {
        out.append(car.name);
    } else {
        out.append(info ? nameOf(*info) : "A vehicle");
    }
}

/* Asks before the saved vehicle of the chosen slot goes. A second press only counts for the slot that was named,
 * and for the same row: the other one may have changed what is in it. */
class SlotQuestion {
  public:
    bool confirms(const char *what) {
        if (asked_ != &chosen() || what_ != what) {
            asked_ = &chosen();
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
    const SavedCar *asked_ = nullptr;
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
    static SavedCar before;
    before = chosen();
    const bool wasFavourite = favourites.has(chosenIndex());
    chosen().save(vehicle, model);
    favourites.set(chosenIndex(), false);
    if (doSettingsFit()) {
        return true;
    }
    chosen() = before;
    favourites.set(chosenIndex(), wasFavourite);
    showHelp(settingsAreFull);
    return false;
}

void saveInFreeSlot(const Vehicle &vehicle, uint64_t model) {
    const int32_t start = chosenIndex();
    for (int32_t i = 0; i < count(cars); i++) {
        const int32_t index = (start + i) % count(cars);
        if (!cars[index].isEmpty()) {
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
    } else if ((chosen().isEmpty() || question.confirms(replaces)) && keep(vehicle, model)) {
        showHelp("Vehicle saved.");
    }
}

void spawn() {
    static VehiclePart room[mostWornParts];
    const SavedCar &car = chosen();
    if (car.isEmpty()) {
        showHelp("This slot is empty.");
    } else {
        spawnVehicle(car.model(), car.parts(room), {}, car.tune);
    }
}

/* The quick wheel can use this row too, where nothing shows which slot it is. */
void clearChosen() {
    if (chosen().isEmpty()) {
        showHelp("This slot is empty.");
    } else if (question.confirms(deletes)) {
        chosen().clear();
        favourites.set(chosenIndex(), false);
        showHelp("The slot is empty now.");
    }
}

void renameCar() {
    static SavedCar *editing;
    if (chosen().isEmpty()) {
        showHelp("Save a vehicle here first.");
        return;
    }
    if (!typeText("Garage name (blank to reset)", chosen().name, [](const char *text) {
            question = {};
            if (!editing || editing->isEmpty()) {
                return;
            }
            while (*text == ' ') {
                text++;
            }
            char name[sizeof editing->name];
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
            char before[sizeof editing->name];
            copyText(before, editing->name);
            copyText(editing->name, name);
            if (!doSettingsFit()) {
                copyText(editing->name, before);
                showHelp(settingsAreFull);
            }
        })) {
        showHelp("The keyboard cannot open now.");
        return;
    }
    editing = &chosen();
}

void toggleFavourite() {
    if (chosen().isEmpty()) {
        showHelp("Save a vehicle here first.");
        return;
    }
    const bool isOne = !favourites.has(chosenIndex());
    favourites.set(chosenIndex(), isOne);
    showHelp(isOne ? "Added to favourites." : "Removed from favourites.");
}

/* --- The saved vehicles by name ----------------------------------------------------------------- */

Item savedItems[count(cars)];
char savedLabels[count(cars)][64];

void pickSaved(const Item &item) {
    const auto index = static_cast<int32_t>(&item.context<SavedCar>() - cars);
    chooseSlot(index);
    requestBack();
}

void spawnFavourite(const Item &item) {
    const auto index = static_cast<int32_t>(&item.context<SavedCar>() - cars);
    if (cars[index].isEmpty() || !favourites.has(index)) {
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
    for (int32_t i = 0; i < count(cars); i++) {
        if (cars[i].isEmpty() || (onlyFavourites && !favourites.has(i))) {
            continue;
        }
        const VehicleInfo *const info = infoOf(cars[i].model());
        TextWriter(savedLabels[used])
            .append("Bank ", (i / slots.max) + 1, ", slot ", (i % slots.max) + 1, ": ",
                    cars[i].name[0] ? cars[i].name
                    : info          ? nameOf(*info)
                                    : "A vehicle");
        savedItems[used] = Action(savedLabels[used], onlyFavourites ? spawnFavourite : pickSaved).with(&cars[i]);
        used++;
    }
    if (used == 0) {
        savedItems[used++] =
            Info(onlyFavourites ? "No favourites yet" : "Nothing is saved yet", [](TextWriter & /*out*/) {});
    }
    (onlyFavourites ? favouritesPage : savedPage).items = {savedItems, used};
}

Page favouritesPage = {.title = "Garage favourites", .opened = openSaved};
Page savedPage = {.title = "Saved vehicles", .opened = openSaved};

/* --- Settings -------------------------------------------------------------------------------- */

constexpr NumberedKeys<count(cars)> keys("garage");
constexpr NumberedKeys<count(cars)> names("car_name");
constexpr NumberedKeys<count(cars)> tunes("car_tune");

template <typename T, T... i> struct Settings {
    // NOLINTNEXTLINE(readability-identifier-naming): a constant, which the linter does not see in a template
    static constexpr Setting table[] = {
        {"garage_bank", bank, banks},
        {"garage_slot", slot, slots},
        {keys.text[i], cars[i].numbers()}...,
        {names.text[i], cars[i].name}...,
        {tunes.text[i], List<uint32_t>(cars[i].tune.data)}...,
        {"garage_favourites", favourites.numbers()},
    };
};

using AllSettings = __make_integer_seq<Settings, int32_t, count(cars)>;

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

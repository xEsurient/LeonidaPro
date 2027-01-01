#include "fake_gfx.hpp"

#include "check.hpp"
#include "game.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string_view>

namespace ol {

FakeGfxState fakeGfx;

namespace {

/* The game reports success as a non-zero byte, not as 1. */
constexpr uint8_t success = 0xe5;

/* How the engine keeps a value: its type and what it holds. */
constexpr size_t typePlace = 0x18;
constexpr size_t dataPlace = 0x20;
constexpr uint32_t numberType = 5;
constexpr uint32_t countType = 4;
constexpr uint32_t countedText = 0x46;
constexpr uint32_t countedObject = 0x48;
constexpr size_t valueSize = 0x30;

uint64_t lastObject;
std::set<uint64_t> loaders;
std::map<uint64_t, uint64_t> transformed; /* from the transform of an object to that object */

/* The engine links the values it returns objects in by address, so they must stay where they are. */
std::map<const uint8_t *, uint64_t> linked;

/* The head of the list of each movie, which leads to one of them, and to itself without any. */
uint64_t listHeads[8][2];
size_t movies;

uint64_t *listHead() {
    return listHeads[movies % std::size(listHeads)];
}

void updateList() {
    uint64_t *const head = listHead();
    head[0] = head[1] = reinterpret_cast<uint64_t>(linked.empty() ? static_cast<const void *>(head) : linked.begin()->first);
}

void forgetLinked() {
    linked.clear();
    if (!fakeGfx.isOldMovieKept) {
        updateList();
    }
    movies++;
    updateList();
}

template <typename T> T readData(const void *value) {
    T data;
    std::memcpy(&data, static_cast<const uint8_t *>(value) + dataPlace, sizeof data);
    return data;
}

void returnOldObject(void *value, uint64_t object) {
    const auto head = reinterpret_cast<uint64_t>(listHead());
    const uint64_t links[] = {head, head};
    std::memcpy(value, links, sizeof links);
    std::memcpy(static_cast<uint8_t *>(value) + typePlace, &countedObject, sizeof countedObject);
    std::memcpy(static_cast<uint8_t *>(value) + dataPlace, &object, sizeof object);
    linked.emplace(static_cast<const uint8_t *>(value), object);
    updateList();
}

void returnObject(void *value) {
    const uint64_t object = ++lastObject;
    returnOldObject(value, object);
}

/* The game counts the uses of a text too, and keeps a pointer to it. */
void returnText(void *value, const std::string &text) {
    static const char *kept;
    kept = text.c_str();
    const char *const *place = &kept;
    const uint64_t link = 0;
    std::memcpy(value, &link, sizeof link);
    std::memcpy(static_cast<uint8_t *>(value) + typePlace, &countedText, sizeof countedText);
    std::memcpy(static_cast<uint8_t *>(value) + dataPlace, &place, sizeof place);
    fakeGfx.unreleasedTexts++;
}

void returnNumber(void *value, double number) {
    std::memcpy(static_cast<uint8_t *>(value) + typePlace, &numberType, sizeof numberType);
    std::memcpy(static_cast<uint8_t *>(value) + dataPlace, &number, sizeof number);
}

/* The engine has a type of its own for whole numbers. */
void returnCount(void *value, uint64_t count) {
    std::memcpy(static_cast<uint8_t *>(value) + typePlace, &countType, sizeof countType);
    std::memcpy(static_cast<uint8_t *>(value) + dataPlace, &count, sizeof count);
}

int32_t countMovedValues() {
    int32_t moved = 0;
    for (const auto &[value, object] : linked) {
        moved += readData<uint64_t>(value) != object ? 1 : 0;
    }
    return moved;
}

/* The letters without the tags. */
std::string lettersOf(std::string_view html) {
    std::string letters;
    bool isTag = false;
    for (const char letter : html) {
        isTag = isTag || letter == '<';
        letters.append(isTag ? 0 : 1, letter);
        isTag = isTag && letter != '>';
    }
    return letters;
}

double heightNeeded(std::string_view html);

double textWidthOf(std::string_view html) {
    if (fakeGfx.widthOf) {
        double width = 0.0;
        for (size_t at = html.find("size=\""); at != std::string_view::npos; at = html.find("size=\"", at + 1)) {
            const size_t start = html.find('>', at) + 1;
            width += fakeGfx.widthOf(std::string(html.substr(start, html.find("</font>", start) - start)),
                                     std::atoi(html.data() + at + 6));
        }
        return width;
    }
    if (fakeGfx.letterWidth == 0.0) {
        return fakeGfx.textWidth;
    }
    const auto letters = static_cast<int32_t>(lettersOf(html).size());
    const size_t size = html.find("size=\"");
    if (fakeGfx.sizeOfLetterWidth != 0.0 && size != std::string_view::npos) {
        return letters * fakeGfx.letterWidth * std::atoi(html.data() + size + 6) / fakeGfx.sizeOfLetterWidth;
    }
    return letters * fakeGfx.letterWidth;
}

uint8_t invoke(void *context, void *result, const char *name, const void * /*args*/, uint32_t /*count*/,
               uint64_t /*extra*/) {
    if (!fakeGfx.hasButtonIcons && std::string_view(name).ends_with(".InputIconV2")) {
        return 0;
    }
    returnObject(result);
    if (fakeGfx.isRecording) {
        fakeGfx.objects[lastObject].kind = name;
    }
    if (std::string_view(name) == "flash.display.Loader") {
        loaders.insert(lastObject);
        fakeGfx.loaders++;
    }
    fakeGfx.lastContext = context;
    return success;
}

uint8_t setMember(void *context, uint64_t object, const char *member, void *value, uint32_t /*a*/, uint32_t /*b*/) {
    const std::string_view name = member;
    if (loaders.contains(object) && (name == "width" || name == "height")) {
        fakeGfx.loaderResizes++;
    }
    uint32_t type = 0;
    std::memcpy(&type, static_cast<const uint8_t *>(value) + typePlace, sizeof type);
    if (type == numberType) {
        fakeGfx.objects[object].numbers[member] = readData<double>(value);
    }
    if (name == "visible") {
        fakeGfx.objects[object].isVisible = readData<uint8_t>(value) != 0;
    } else if (name == "mask") {
        fakeGfx.objects[object].mask = readData<uint64_t>(value);
    } else if (fakeGfx.isRecording && name == "url") {
        fakeGfx.objects[object].url = readData<const char *>(value);
    }
    if (name == "colorTransform" && transformed.contains(object)) {
        auto &numbers = fakeGfx.objects[transformed[object]].numbers;
        for (const char *const part : {"redMultiplier", "greenMultiplier", "blueMultiplier"}) {
            numbers[part] = fakeGfx.objects[readData<uint64_t>(value)].numbers[part];
        }
    }
    fakeGfx.sets++;
    if (name == "redMultiplier") {
        fakeGfx.tint[0] = readData<double>(value);
    } else if (name == "greenMultiplier") {
        fakeGfx.tint[1] = readData<double>(value);
    } else if (name == "blueMultiplier") {
        fakeGfx.tint[2] = readData<double>(value);
    } else if (name == "url") {
        fakeGfx.url = readData<const char *>(value);
    } else if (name == "htmlText") {
        fakeGfx.objects[object].html = readData<const char *>(value);
        fakeGfx.text.append(fakeGfx.objects[object].html).append("\n");
    }
    fakeGfx.lastContext = context;
    fakeGfx.draws++;
    return success;
}

uint8_t getVariable(void *context, void * /*out*/, const char *name, uint32_t /*a*/, uint32_t /*b*/, uint32_t /*c*/) {
    fakeGfx.lastContext = context;
    if (std::string_view(name) != "root") {
        return success;
    }
    fakeGfx.builds++;
    forgetLinked();
    return fakeGfx.isBroken ? 0 : success;
}

uint8_t getMember(void *context, uint64_t object, const char *member, void *out, uint32_t /*a*/, uint32_t /*b*/) {
    const std::string_view name = member;
    if (loaders.contains(object) && name == "width") {
        returnNumber(out, fakeGfx.imageWidth);
    } else if (name == "textWidth") {
        returnNumber(out, textWidthOf(fakeGfx.objects[object].html));
    } else if (name == "textHeight") {
        returnNumber(out, heightNeeded(fakeGfx.objects[object].html));
    } else if (name == "numChildren") {
        returnCount(out, fakeGfx.objects[object].children.size());
    } else if (name == "name") {
        returnText(out, fakeGfx.objects[object].name);
    } else if (fakeGfx.objects[object].numbers.contains(member)) {
        returnNumber(out, fakeGfx.objects[object].numbers[member]);
    } else if (name == "graphics") {
        returnOldObject(out, object); /* its calls are kept with the shape */
    } else {
        returnObject(out);
        if (name == "transform") {
            transformed[lastObject] = object;
        }
    }
    fakeGfx.lastContext = context;
    return success;
}

/* An object is in one place only. */
void removeFromParent(uint64_t child) {
    for (auto &[number, object] : fakeGfx.objects) {
        std::erase(object.children, child);
    }
}

void changeChildren(uint64_t parent, std::string_view name, const void *args) {
    const auto child = readData<uint64_t>(args);
    removeFromParent(child);
    std::vector<uint64_t> &children = fakeGfx.objects[parent].children;
    if (name == "addChild") {
        children.push_back(child);
    } else if (name == "addChildAt") {
        const auto place = readData<double>(static_cast<const uint8_t *>(args) + valueSize);
        children.insert(children.begin() + static_cast<ptrdiff_t>(place), child);
    }
}

void release(void *value, uint64_t /*data*/) {
    fakeGfx.unreleasedTexts -= linked.erase(static_cast<const uint8_t *>(value)) == 0 ? 1 : 0;
    updateList();
}

/* Keeps a call with its numbers. */
void record(uint64_t object, std::string_view name, const void *args, uint32_t count) {
    FakeObject &target = fakeGfx.objects[object];
    if (name == "clear") {
        target.calls.clear();
        return;
    }
    if (name == "load") {
        target.url = fakeGfx.objects[readData<uint64_t>(args)].url;
    }
    FakeCall call = {.name = std::string(name), .numbers = {}};
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *const value = static_cast<const uint8_t *>(args) + (i * valueSize);
        uint32_t type = 0;
        std::memcpy(&type, value + typePlace, sizeof type);
        call.numbers.push_back(type == numberType      ? readData<double>(value)
                               : type == countedObject ? static_cast<double>(readData<uint64_t>(value))
                                                       : 0.0);
    }
    target.calls.push_back(std::move(call));
}

uint8_t invokeMember(void *context, uint64_t object, void *result, const char *member, void *args, uint32_t count) {
    const std::string_view name = member;
    fakeGfx.calls++;
    if (fakeGfx.isRecording && !name.ends_with("Child") && !name.starts_with("addChild")) {
        record(object, name, args, count);
    }
    if (name == "getChildAt") {
        const auto place = static_cast<size_t>(readData<double>(args));
        const std::vector<uint64_t> &children = fakeGfx.objects[object].children;
        if (place >= children.size()) {
            return 0;
        }
        returnOldObject(result, children[place]);
    } else if (name == "addChild" || name == "addChildAt" || name == "removeChild") {
        changeChildren(object, name, args);
    } else if (name == "clear") {
        fakeGfx.objects[object].drawn.clear();
    } else if (name.starts_with("draw")) {
        fakeGfx.objects[object].drawn.emplace_back(name);
    }
    const bool isLoader = loaders.contains(object);
    fakeGfx.loads += isLoader && name == "load" ? 1 : 0;
    fakeGfx.unloads += isLoader && name == "unload" ? 1 : 0;
    if (name == "initializePress") {
        fakeGfx.buttonIcons.push_back(static_cast<int32_t>(readData<double>(args)));
    }
    fakeGfx.gradients += name == "beginGradientFill" ? 1 : 0;
    fakeGfx.lastContext = context;
    return success;
}

/* A text that the menu shows, and where its letters are for sure. */
struct ShownText {
    std::string letters;
    double x;
    double y;
};

/* Each only once, as a menu is rendered many times. */
void failOnce(const std::string &message) {
    static std::set<std::string> known;
    if (known.insert(message).second) {
        check::fail(__FILE__, __LINE__, message);
    }
}

/* The engine draws no letter that does not fit into the height of its field, and says nothing: a menu whose fields had a
 * height of 0 was blank on the console. Its width of the text is right all the same. */
double heightNeeded(std::string_view html) {
    constexpr double lineHeight = 1.3; /* the note box, which shows on the console, gives it 1.45 */
    double height = 0.0;
    for (size_t line = html.find("<p "); line != std::string_view::npos; line = html.find("<p ", line + 1)) {
        const std::string_view rest = html.substr(line, html.find("</p>", line) - line);
        double largest = 0.0;
        for (size_t at = rest.find("size=\""); at != std::string_view::npos; at = rest.find("size=\"", at + 1)) {
            largest = std::max(largest, std::atof(rest.data() + at + 6));
        }
        height += largest * lineHeight;
    }
    return height;
}

/* What is drawn after a text, in the same menu, may not be on its letters. */
void checkNotCovered(const FakeObject &shape, const std::vector<ShownText> &texts) {
    constexpr double seeThrough = 0.5;
    double alpha = 0.0;
    for (const FakeCall &call : shape.calls) {
        const std::vector<double> &n = call.numbers;
        if (call.name == "beginFill") {
            alpha = n.at(1);
        } else if (call.name == "beginGradientFill") {
            alpha = 0.0;
        } else if (call.name == "drawRoundRect" && alpha > seeThrough) {
            for (const ShownText &text : texts) {
                if (text.x > n[0] && text.x < n[0] + n[2] && text.y > n[1] && text.y < n[1] + n[3]) {
                    failOnce('"' + text.letters + "\" is behind a shape that was drawn after it");
                }
            }
        }
    }
}

/* Goes through what is on the screen, from back to front. */
void checkTexts(uint64_t number, const std::set<uint64_t> &masks, std::vector<ShownText> &texts) {
    const auto found = fakeGfx.objects.find(number);
    if (found == fakeGfx.objects.end() || !found->second.isVisible || masks.contains(number)) {
        return;
    }
    const FakeObject &object = found->second;
    const std::string letters = lettersOf(object.html);
    if (letters.find_first_not_of(' ') != std::string::npos) {
        const auto numberOf = [&](const char *name) {
            const auto place = object.numbers.find(name);
            return place == object.numbers.end() ? 0.0 : place->second;
        };
        const double height = numberOf("height");
        const double width = numberOf("width");
        const double needed = heightNeeded(object.html);
        if (height < needed - 1.0 || width <= 0.0) {
            failOnce('"' + letters + "\" cannot be seen: its field is " + std::to_string(width) + " wide and " +
                     std::to_string(height) + " high, and needs " + std::to_string(needed));
        }
        constexpr double inside = 5.0;
        const bool isRight = object.html.find("align=\"right\"") != std::string::npos;
        const bool isCenter = object.html.find("align=\"center\"") != std::string::npos;
        texts.push_back({.letters = letters,
                         .x = numberOf("x") + (isRight ? width - inside : isCenter ? width / 2.0 : inside),
                         .y = numberOf("y") + (needed / 2.0)});
    }
    checkNotCovered(object, texts);
    for (const uint64_t child : object.children) {
        checkTexts(child, masks, texts);
    }
}

/* The menu may be in front of what the features show, so each has its own list. */
void checkTexts() {
    std::set<uint64_t> masks;
    for (const auto &[number, object] : fakeGfx.objects) {
        masks.insert(object.mask);
    }
    masks.erase(0);
    for (const uint64_t child : fakeGfx.objects[0].children) {
        std::vector<ShownText> texts;
        checkTexts(child, masks, texts);
    }
}

/* The layout of the fake objects, the same as in the game. */
void putLayout() {
    using test::put;
    put(values::hudAsset, 824569);
    put(values::blurTexture, 0xdd31fa76);
    put(values::holderMovie, 0xc0);
    put(values::movieContext, 0x18);
    put(values::movieDef, 0x48);
    put(values::movieStage, 0x58);
    put(values::defPath, 0x68);
    put(values::stageRoot, 0xd8);
    put(values::rootChildren, 0xe0);
    put(values::movieListCount, 0x1c);
    put(values::movieListEntries, 0x20);
    put(values::entryHolder, 0x1348);
    put(values::stringText, 0xc);
    put(values::creatorTextures, 0x10);
    put(values::createArgsFlags, 0x10);
    put(values::imageReleaseSlot, 3);
    put(values::imageTexture, 0x38);
    put(values::texturePitch, 0x8);
    put(values::textureSize, 0x10);
    put(values::textureData, 0x18);
}

} // namespace

void putPointer(void *object, size_t place, const void *pointer) {
    std::memcpy(static_cast<uint8_t *>(object) + place, &pointer, sizeof pointer);
}

FakeMovie::FakeMovie(const char *path, uint32_t children) : rootSlot_(root_) {
    putPointer(holder_, 0xc0, movie_);
    putPointer(movie_, 0x18, &context_);
    putPointer(movie_, 0x48, definition_);
    putPointer(movie_, 0x58, stage_);
    putPointer(definition_, 0x68, path);
    putPointer(stage_, 0xd8, &rootSlot_);
    std::memcpy(root_ + 0xe0, &children, sizeof children);
}

void FakeMovie::render(int32_t times) {
    for (int32_t i = 0; i < times; i++) {
        fakeGfx.text.clear();
        fakeGfx.gradients = 0;
        fakeGfx.calls = fakeGfx.sets = 0;
        ol_core_render(holder_);
        BannerBox &banner = test::game.host.shared->banner;
        if (test::game.bringsBanners) {
            banner.there = banner.wanted;
        }
        checkTexts();
    }
    fakeGfx.movedValues = countMovedValues();
    fakeGfx.keptValues = static_cast<int32_t>(linked.size());
}

void FakeMovie::replaceWith(FakeMovie *next) {
    putPointer(holder_, 0xc0, next ? next->movie_ : nullptr);
}

void FakeMovie::shareContextOf(const FakeMovie &other) {
    putPointer(movie_, 0x18, &other.context_);
}

uint64_t addFakeObject(uint64_t parent, const FakeObject &object) {
    const uint64_t number = ++lastObject;
    fakeGfx.objects[number] = object;
    fakeGfx.objects[parent].children.push_back(number);
    return number;
}

void installFakeGfx(Host &host) {
    /* Four pixels, each with a colour of its own. */
    static uint8_t data[(Picture::colors * 3) + 9] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
    constexpr uint8_t stored[] = {1, 4, 0, 0xFB, 0xFF, 0, 1, 2, 3}; /* the last block, not packed, 4 bytes */
    std::ranges::copy(stored, std::end(data) - 9);
    const bool isRecording = fakeGfx.isRecording; /* these two are for the test, which sets them before it starts */
    double (*const widthOf)(const std::string &text, int32_t size) = fakeGfx.widthOf;
    fakeGfx = {};
    fakeGfx.isRecording = isRecording;
    fakeGfx.widthOf = widthOf;
    lastObject = 0;
    loaders.clear();
    transformed.clear();
    forgetLinked();
    test::put(addresses::gfxInvoke, invoke);
    test::put(addresses::gfxSetMember, setMember);
    test::put(addresses::gfxGetMember, getVariable);
    test::put(addresses::gfxGetMemberObj, getMember);
    test::put(addresses::gfxInvokeMember, invokeMember);
    test::put(addresses::gfxRelease, release);
    putLayout();
    for (int32_t i = 0; i < bannerCount; i++) {
        host.headers[i] = host.footers[i] = {.data = data, .size = sizeof data, .width = 2, .height = 2};
    }
}

std::pair<uint64_t, uint64_t> linkedPlaces() {
    return linked.empty() ? std::pair<uint64_t, uint64_t>{}
                          : std::pair{reinterpret_cast<uint64_t>(linked.begin()->first),
                                      reinterpret_cast<uint64_t>(linked.rbegin()->first) + valueSize};
}

} // namespace ol

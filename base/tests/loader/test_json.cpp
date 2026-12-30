#include "check.hpp"

#include "ol_loader/json.hpp"

#include <string>

using namespace ol::loader;

namespace {

bool isRight(const std::string &text) {
    JsonReader json(text);
    json.skip();
    return json.isDone();
}

} // namespace

TEST(readsJson) {
    JsonReader json(R"( {"a" : "x\n\"\/\u00e9é", "b":true,"c":[1,2 , 3],"d":{"e":[]},"f":false,"g":-1.5e3,"h":null} )");
    std::string a;
    int32_t sum = 0;
    bool b = false;
    CHECK(json.object([&](std::string_view key) {
        if (key == "a") {
            a = json.string().value_or("");
        } else if (key == "b") {
            b = json.boolean().value_or(false);
        } else if (key == "c") {
            json.array([&] { sum += json.integer().value_or(100); });
        } else {
            json.skip();
        }
    }));
    CHECK(json.isDone());
    CHECK_EQUAL(a, "x\n\"/?é");
    CHECK(b);
    CHECK_EQUAL(sum, 6);
}

TEST(refusesWhatIsNoJson) {
    for (const char *right : {"{}", "[]", "[{},[]]", "\"\"", "0", "[true,null]"}) {
        CHECK(isRight(right));
    }
    const std::string deep = std::string(9, '[') + std::string(9, ']');
    CHECK(isRight(deep.substr(1, 16)));
    for (const std::string &wrong :
         {std::string(),           std::string("{"),          std::string("{}x"),          std::string("{\"a\"}"),
          std::string("{\"a\":}"), std::string("{a:1}"),      std::string("[1,]"),         std::string("[,1]"),
          std::string("[1 2]"),    std::string("{\"a\":1,}"), std::string("\"a"),          std::string("\"\\"),
          std::string("\"\\x\""),  std::string("\"\\u12\""),  std::string("\"\n\""),       std::string("tru"),
          std::string("<html>"),   std::string("[}"),         std::string(1'000'000, '['), deep}) {
        CHECK(!isRight(wrong));
    }
}

/* Whatever is read wrongly ends the reading, also in a list that would go on for ever. */
TEST(aWrongKindOfValueIsAnError) {
    for (const char *text : {"[1,2]", "[\"a\"]", "[{}]"}) {
        JsonReader json(text);
        int32_t times = 0;
        json.array([&] {
            json.boolean();
            times++;
        });
        CHECK(!json.isDone());
        CHECK_EQUAL(times, 1);
    }
    JsonReader large("99999999999");
    CHECK(!large.integer());
    JsonReader lazy("[1]");
    CHECK(!lazy.array([] {}));
}

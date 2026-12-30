#include "check.hpp"
#include "fake_manager.hpp"

using namespace ol::loader;

namespace {

const std::string slotKey = "repo/leonidapro@1a2b3c4d";

} // namespace

TEST(asksPayloadManagerForItsCopies) {
    FakeManager manager;
    manager.slots = {{.key = slotKey, .version = "v1.51.5", .latest = "v1.51.5", .fresh = "v1.52.0"},
                     {.key = "local/leonidapro", .kind = "local"},
                     {.key = "repo/leonidapro@2", .version = "1.50.0", .reason = "source_removed"}};
    CHECK(manager.client().check() == ManagerAnswer::Fine);
    const ManagerStatus status = manager.client().status("leonidapro", false);
    CHECK(status.answer == ManagerAnswer::Fine);
    CHECK_EQUAL(status.copies.size(), 3U);
    CHECK_EQUAL(status.copies[0].slot, slotKey);
    CHECK_EQUAL(status.copies[0].installed, 1'051'005);
    CHECK_EQUAL(status.copies[0].latest, 1'051'005);
    CHECK(status.copies[0].isUpdatable && !status.copies[0].isLocal);
    CHECK(status.copies[1].isLocal && !status.copies[1].isUpdatable);
    CHECK_EQUAL(status.copies[2].reason, "source_removed");
    CHECK_EQUAL(manager.client().status("leonidapro", true).copies[0].latest, 1'052'000);

    const ManagerUpdate update = manager.client().update(slotKey);
    CHECK(update.answer == ManagerAnswer::Fine && update.isUpdated);
    CHECK_EQUAL(update.version, 1'052'000);
    CHECK(!manager.client().update(slotKey).isUpdated);
    manager.stop();
    CHECK_EQUAL(manager.requests[3], "POST /api/v1/update?slot=repo%2Fleonidapro%401a2b3c4d");
}

TEST(tellsWhyPayloadManagerCannotBeAsked) {
    FakeManager manager;
    manager.isOff = true;
    CHECK(manager.client().check() == ManagerAnswer::Off);
    CHECK(manager.client().status("leonidapro", false).answer == ManagerAnswer::Off);
    CHECK(manager.client().update(slotKey).answer == ManagerAnswer::Off);
    manager.isOff = false;
    CHECK(manager.client().status("else", false).answer == ManagerAnswer::Refused);
    const ManagerUpdate update = manager.client().update(slotKey);
    CHECK(update.answer == ManagerAnswer::Refused);
    CHECK_EQUAL(update.error, "not_installed");
    manager.level = 0;
    CHECK(manager.client().check() == ManagerAnswer::TooOld);
    for (const std::string &page :
         {FakeManager::http(200, "<html></html>"), FakeManager::http(404, "nothing"),
          FakeManager::http(404, R"({"error":"Not found"})"), FakeManager::error(404, "not_found")}) {
        manager.answers = [&page](const std::string &) { return page; };
        CHECK(manager.client().check() == ManagerAnswer::TooOld);
        CHECK(manager.client().status("leonidapro", false).answer != ManagerAnswer::Fine);
    }
    manager.answers = nullptr;
    const PayloadManager gone = manager.client();
    manager.stop();
    CHECK(gone.check() == ManagerAnswer::NotThere);
    CHECK(gone.status("leonidapro", false).answer == ManagerAnswer::NotThere);
}

TEST(aSlowPayloadManagerIsNotWaitedForForEver) {
    FakeManager manager;
    manager.delay = std::chrono::milliseconds(600);
    manager.slots = {{.key = slotKey, .version = "v1.51.5", .latest = "v1.52.0"}};
    const auto start = std::chrono::steady_clock::now();
    CHECK(manager.client(150).status("leonidapro", false).answer == ManagerAnswer::NoAnswer);
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::milliseconds(500));
    CHECK(manager.client().update(slotKey).isUpdated);

    FakeManager dripping;
    dripping.answers = [](const std::string &) { return "HTTP/1.1 200 X\r\nContent-Length: 500\r\n\r\n{"; };
    CHECK(dripping.client(150).check() == ManagerAnswer::Unclear); /* it closed in the middle */
}

TEST(takesNoAnswerThatIsNotWhole) {
    const std::string body = R"({"ok":true,"slots":[]})";
    const std::string good = FakeManager::http(200, body);
    CHECK(readHttp(good, false)->body == body);
    CHECK_EQUAL(readHttp("HTTP/1.1 404 X\r\n\r\nabc", true)->status, 404);
    CHECK(!readHttp("HTTP/1.1 404 X\r\n\r\nabc", false)); /* without a length, only the end tells */
    for (const std::string &wrong :
         {good.substr(0, good.size() - 1), good + "x", "x" + good, std::string("HTTP/1.1 200\r\n\r\n"), std::string(),
          std::string("HTTP/1.1 2x0 X\r\n\r\n"),
          std::string("HTTP/1.1 200 X\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n"),
          std::string("HTTP/1.1 200 X\r\nContent-Length: 1\r\nContent-Length: 2\r\n\r\nab"),
          std::string("HTTP/1.1 200 X\r\nContent-Length: -1\r\n\r\n"),
          std::string("HTTP/1.1 200 X\r\nContent-Length: 99999999999\r\n\r\n"),
          "HTTP/1.1 200 X\r\nA: " + std::string(9'000, 'a') + "\r\n\r\n"}) {
        CHECK(!readHttp(wrong, true));
    }

    FakeManager manager;
    const auto isTaken = [&manager](const std::string &text) {
        manager.answers = [text](const std::string &) { return FakeManager::http(200, text); };
        return manager.client().status("leonidapro", false).answer == ManagerAnswer::Fine;
    };
    CHECK(isTaken(body));
    CHECK(isTaken(R"({"new":[{}],"slots":[{"slot":"a","new":1}],"ok":true})"));
    for (const std::string &wrong :
         {std::string(R"({"ok":true})"), std::string(R"({"slots":[]})"), std::string(R"({"ok":"true","slots":[]})"),
          std::string(R"({"ok":true,"slots":{}})"), std::string(R"({"ok":true,"slots":[1]})"),
          std::string(R"({"ok":true,"slots":[{}]})"), std::string(R"({"ok":true,"slots":[],"slots":[]})"),
          std::string(R"({"ok":true,"slots":[{"slot":"a b"}]})"),
          std::string(R"({"ok":true,"slots":[{"slot":"a\r\nX: y"}]})"),
          R"({"ok":true,"slots":[{"slot":")" + std::string(128, 'a') + "\"}]}",
          std::string(R"({"ok":true,"slots":[]}{})"), std::string(R"({"ok":true,"slots":[)"),
          "{\"ok\":true,\"slots\":[],\"a\":\"" + std::string(300'000, 'a') + "\"}"}) {
        CHECK(!isTaken(wrong));
    }
    std::string many = R"({"ok":true,"slots":[{"slot":"a"})";
    for (int32_t i = 0; i < 5'000; i++) {
        many += R"(,{"slot":"a"})";
    }
    CHECK(isTaken(many + "]}"));
    CHECK_EQUAL(manager.client().status("leonidapro", false).copies.size(), 16U);
}

TEST(readsVersionsWithAndWithoutALetter) {
    CHECK_EQUAL(managerVersion("v1.52.0"), 1'052'000);
    CHECK_EQUAL(managerVersion("1.52.0"), 1'052'000);
    for (const char *wrong : {"", "v", "vv1.52.0", "1.52", "1.52.0-beta", "latest"}) {
        CHECK_EQUAL(managerVersion(wrong), 0);
    }
}

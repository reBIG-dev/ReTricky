#include "retricky/modding/json.h"
#include "retricky/modding/mod_texts.h"

#include "simple_test.h"

#include <filesystem>
#include <string>

using json::parse;
using json::Value;

namespace {

void readsValues() {
    const auto value = parse(R"( {"Name": "a", "list": [1, "2", {"x": -3.5e1}, true, null],)"
                             R"( "empty": {}, "none": []} )");
    CHECK(value.has_value());
    if (!value) {
        return;
    }

    CHECK_EQUAL(value->textOf("name"), std::string("a"));
    CHECK_EQUAL(value->textOf("list"), std::string());
    CHECK(value->find("other") == nullptr);
    const auto& list = value->listOf("list");
    CHECK_EQUAL(list.size(), std::size_t{5});
    if (list.size() == 5) {
        CHECK_EQUAL(list[0].number, 1.0);
        CHECK_EQUAL(list[2].numberOf("x", 0), -35);
        CHECK(list[3].kind == Value::Kind::kBoolean);
        CHECK(list[4].kind == Value::Kind::kNothing);
    }
}

void readsNumbersWrittenAsTexts() {
    const auto value = parse(R"({"a": "12", "b": "x", "c": 1e99})");
    CHECK(value.has_value());
    if (value) {
        CHECK_EQUAL(value->numberOf("a", 7), 12);
        CHECK_EQUAL(value->numberOf("b", 7), 7);
        CHECK_EQUAL(value->numberOf("c", 7), 7);
    }
}

void readsEscapedCharacters() {
    const auto value = parse(R"(["\"\\\/\n", "\u00e9\u6ed1", "\ud83d\ude00"])");
    CHECK(value && value->items.size() == 3);
    if (value && value->items.size() == 3) {
        CHECK_EQUAL(value->items[0].text, std::string("\"\\/\n"));
        CHECK_EQUAL(value->items[1].text, std::string("\xC3\xA9\xE6\xBB\x91"));
        CHECK_EQUAL(value->items[2].text, std::string("\xF0\x9F\x98\x80"));
    }
}

void refusesDamagedFiles() {
    const std::string whole = R"({"a": ["b\u0041", {"c": 1}], "d": true})";
    CHECK(parse(whole).has_value());
    CHECK(parse("\xEF\xBB\xBF" + whole).has_value()); // As some editors save it.
    for (std::size_t size = 0; size < whole.size(); ++size) {
        CHECK(!parse(std::string_view(whole).substr(0, size)));
    }
    CHECK(!parse(whole + "x"));
    CHECK(!parse(R"({"a" 1})"));
    CHECK(!parse(R"(["\u00g0"])"));
    CHECK(!parse(std::string(100000, '[')));
}

void convertsTexts() {
    CHECK_EQUAL(mod_texts::toGameLetters("caf\xC3\xA9 \xE6\xBB\x91\n"), std::string("caf\xE9 ? "));
    CHECK_EQUAL(mod_texts::toUtf8("caf\xE9"), std::string("caf\xC3\xA9"));
    CHECK(mod_texts::isSame("Brodi", "bRODI"));
    CHECK(!mod_texts::isSame("Brodi", "Brod"));
    CHECK_EQUAL(json::inQuotes("a\"b\\"), std::string("\"a\\\"b\\\\\""));
}

void namesThatAreNotUnicodeAreLeftOut() {
    CHECK_EQUAL(mod_texts::utf8(std::filesystem::path(u8"caf\u00e9 \u6ed1 \U0001F3C2.png")),
                std::string("caf\xC3\xA9 \xE6\xBB\x91 \xF0\x9F\x8F\x82.png"));
#ifdef _WIN32
    const std::wstring half(1, wchar_t{0xD800});
    CHECK_EQUAL(mod_texts::utf8(std::filesystem::path(half)), std::string());
#else
    for (const char* name : {"\xFF.png", "caf\xC3", "caf\xC3.png", "\x80", "\xC0\xAF",
                             "\xED\xA0\x80", "\xF8\x88\x80\x80\x80", "\xF4\x90\x80\x80"}) {
        CHECK_EQUAL(mod_texts::utf8(std::filesystem::path(name)), std::string());
    }
#endif
}

} // namespace

int main() {
    RUN_TEST(readsValues);
    RUN_TEST(readsNumbersWrittenAsTexts);
    RUN_TEST(readsEscapedCharacters);
    RUN_TEST(refusesDamagedFiles);
    RUN_TEST(convertsTexts);
    RUN_TEST(namesThatAreNotUnicodeAreLeftOut);
    return simple_test::finish();
}

#include "release_info.h"

#include "simple_test.h"

#include <string>

using namespace retricky;
using namespace retricky::launcher;

namespace {

bool newer(const std::string& a, const std::string& b) {
    return isNewer(parseVersion(a).value(), parseVersion(b).value());
}

// Part of GitHub's answer, with the fields in its order.
std::string releaseWith(const std::string& tag, const std::string& files) {
    return R"({"url": "https://api.example/1", "assets_url": "https://api.example/1/assets",
        "tag_name": ")" +
           tag + R"(", "name": "The \"tag_name\" release", "prerelease": false,
        "assets": [)" +
           files + "]}";
}

std::string file(const std::string& name, const std::string& digest) {
    return R"({"name": ")" + name + R"(", "label": null, "uploader": {"login": "someone"},
        "size": 69000000, "digest": )" +
           digest + R"(, "download_count": 3, "browser_download_url": "https://dl.example/)" +
           name + "\"}";
}

} // namespace

void readsVersions() {
    CHECK_EQUAL(versionText(parseVersion("v1.0").value()), "1.0");
    CHECK_EQUAL(versionText(parseVersion("v1.12").value()), "1.12");
    CHECK_EQUAL(versionText(parseVersion("2.0.0").value()), "2.0");
    CHECK_EQUAL(versionText(parseVersion("V1.1.2").value()), "1.1.2");
}

void refusesWhatIsNotAVersion() {
    for (const char* tag : {"", "v", "v1", "v1.", "v1,1", "v2.0-beta", "v1.2.3.4", "nightly",
                            "v1..2", "v99999999999.0"}) {
        CHECK(!parseVersion(tag));
    }
}

void knowsWhichIsNewer() {
    CHECK(newer("v1.1", "v1.0"));
    CHECK(newer("v2.0", "v1.9"));
    CHECK(newer("v1.10", "v1.9"));
    CHECK(newer("v1.1.1", "v1.1"));
    CHECK(newer("v1.0", "v0.1.0"));
    CHECK(!newer("v1.0", "v1.0.0"));
    CHECK(!newer("v1.9", "v2.0"));
}

void findsTheDownloadForTheSystem() {
    const std::string json =
        releaseWith("v1.1", file("ReTricky-1.1-linux-x64.zip", "\"sha256:11\"") + "," +
                                file("ReTricky-1.1-windows-x64.zip.txt", "\"sha256:22\"") + "," +
                                file("ReTricky-1.1-windows-x64.zip", "\"sha256:AB33\""));
    const Release release = readRelease(json, "windows").value();
    CHECK_EQUAL(versionText(release.version), "1.1");
    CHECK(release.download.has_value());
    CHECK_EQUAL(release.download->name, "ReTricky-1.1-windows-x64.zip");
    CHECK_EQUAL(release.download->address, "https://dl.example/ReTricky-1.1-windows-x64.zip");
    CHECK_EQUAL(release.download->sha256, "ab33");
    CHECK_EQUAL(release.download->size, 69000000u);
    CHECK(!readRelease(json, "macos")->download);
}

void offersNothingThatCannotBeChecked() {
    const std::string json = releaseWith("v1.1", file("ReTricky-1.1-windows-x64.zip", "null"));
    CHECK(!readRelease(json, "windows")->download);
    CHECK(!readRelease(releaseWith("v1.1", ""), "windows")->download);
}

void refusesOtherAnswers() {
    CHECK(!readRelease("", "windows"));
    CHECK(!readRelease(R"({"message": "Not Found"})", "windows"));
    CHECK(!readRelease(releaseWith("nightly", ""), "windows"));
}

void readsTheNotes() {
    const std::string json = R"({"html_url": "https://github.example/v1.0",
        "author": {"html_url": "https://github.example/someone"},
        "tag_name": "v1.0", "name": "ReTricky \"1.0\"", "assets": [)" +
                             file("ReTricky-1.0-windows-x64.zip", "\"sha256:11\"") +
                             R"(], "published_at": "2026-12-28T23:06:22Z",
        "body": "## One\r\n- a \"body\": \\ \u00e9 \u2022 \ud83c\udfc2"})";
    const Release release = readRelease(json, "windows").value();
    CHECK_EQUAL(release.name, "ReTricky \"1.0\"");
    CHECK_EQUAL(release.page, "https://github.example/v1.0");
    CHECK_EQUAL(release.published, "2026-12-28T23:06:22Z");
    CHECK_EQUAL(release.notes, "## One\r\n- a \"body\": \\ \xC3\xA9 \xE2\x80\xA2 \xF0\x9F\x8F\x82");
    CHECK(release.download.has_value());

    // Answers that stop in the middle.
    for (std::size_t length = 0; length < json.size(); ++length) {
        readRelease(json.substr(0, length), "windows");
    }
    CHECK_EQUAL(readRelease(releaseWith("v1.0", ""), "windows")->notes, "");
}

int main() {
    RUN_TEST(readsVersions);
    RUN_TEST(refusesWhatIsNotAVersion);
    RUN_TEST(knowsWhichIsNewer);
    RUN_TEST(findsTheDownloadForTheSystem);
    RUN_TEST(offersNothingThatCannotBeChecked);
    RUN_TEST(refusesOtherAnswers);
    RUN_TEST(readsTheNotes);
    return simple_test::finish();
}

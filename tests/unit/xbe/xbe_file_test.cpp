#include "retricky/xbe/xbe_file.h"

#include "simple_test.h"
#include "test_xbe_builder.h"

#include <string>
#include <vector>

using namespace retricky::xbe;

namespace {

bool throwsXbeError(std::vector<char> bytes) {
    try {
        XbeFile file(std::move(bytes));
    } catch (const XbeError&) {
        return true;
    }
    return false;
}

} // namespace

void readsCertificate() {
    const XbeFile xbe(test_xbe::build());
    CHECK_EQUAL(xbe.certificate().titleId, std::uint32_t(0x12345678));
    CHECK_EQUAL(xbe.titleIdText(), std::string("12345678"));
    CHECK_EQUAL(xbe.certificate().titleName, std::string("Test Game"));
    CHECK_EQUAL(xbe.certificate().gameRegion, std::uint32_t(1));
    CHECK_EQUAL(xbe.certificate().version, std::uint32_t(3));
}

void readsSections() {
    const XbeFile xbe(test_xbe::build());
    CHECK_EQUAL(xbe.sections().size(), std::size_t(2));
    CHECK_EQUAL(xbe.sections()[0].name, std::string(".text"));
    CHECK(xbe.sections()[0].executable);
    CHECK(!xbe.sections()[0].writable);
    CHECK_EQUAL(xbe.sections()[1].name, std::string(".rdata"));
    CHECK(xbe.sectionAt(test_xbe::kTextAddress + 5) == &xbe.sections()[0]);
    CHECK(xbe.sectionAt(0x50000) == nullptr);
}

void readsLibraryVersions() {
    const XbeFile xbe(test_xbe::build());
    CHECK_EQUAL(xbe.libraries().size(), std::size_t(1));
    CHECK_EQUAL(xbe.libraries()[0].name, std::string("D3D8"));
    CHECK_EQUAL(xbe.libraries()[0].build, std::uint16_t(3925));
}

void decodesRetailEntryPointAndImports() {
    const XbeFile xbe(test_xbe::build());
    CHECK(xbe.buildKind() == BuildKind::Retail);
    CHECK_EQUAL(xbe.entryPoint(), test_xbe::kEntryPoint);
    CHECK(xbe.kernelImports() == std::vector<std::uint32_t>({1, 49, 187}));
    CHECK_EQUAL(xbe.kernelImportTableAddress(), test_xbe::kDataAddress);
    CHECK_EQUAL(xbe.headerSize(), test_xbe::kHeaderSize);
}

void decodesDebugEntryPoint() {
    test_xbe::Options options;
    options.debugBuild = true;
    const XbeFile xbe(test_xbe::build(options));
    CHECK(xbe.buildKind() == BuildKind::Debug);
    CHECK_EQUAL(xbe.entryPoint(), test_xbe::kEntryPoint);
    CHECK_EQUAL(xbe.kernelImports().size(), std::size_t(3));
}

void rejectsFileWithoutMagic() {
    std::vector<char> bytes = test_xbe::build();
    bytes[0] = 'Z';
    CHECK(throwsXbeError(bytes));
}

void rejectsTruncatedFile() {
    std::vector<char> bytes = test_xbe::build();
    bytes.resize(0x1800); // Cuts off the .rdata section
    CHECK(throwsXbeError(bytes));
}

void rejectsTinyFile() {
    CHECK(throwsXbeError(std::vector<char>(16, '\0')));
}

int main() {
    RUN_TEST(readsCertificate);
    RUN_TEST(readsSections);
    RUN_TEST(readsLibraryVersions);
    RUN_TEST(decodesRetailEntryPointAndImports);
    RUN_TEST(decodesDebugEntryPoint);
    RUN_TEST(rejectsFileWithoutMagic);
    RUN_TEST(rejectsTruncatedFile);
    RUN_TEST(rejectsTinyFile);
    return simple_test::finish();
}

#include "retricky/core/guest_memory.h"

#include "simple_test.h"

#include <array>

using namespace retricky::core;

namespace {

bool throwsGuestMemoryError(void (*action)(GuestMemory&), GuestMemory& memory) {
    try {
        action(memory);
    } catch (const GuestMemoryError&) {
        return true;
    }
    return false;
}

} // namespace

void committedMemoryStartsAsZeros() {
    GuestMemory memory;
    memory.commit(0x10000, 0x2000);
    CHECK(memory.isCommitted(0x10000));
    CHECK(memory.isCommitted(0x11FFF));
    CHECK(!memory.isCommitted(0x12000));
    CHECK_EQUAL(memory.read32(0x10000), 0u);
    CHECK_EQUAL(memory.read32(0x11FFC), 0u);
}

void commitRoundsToWholePages() {
    GuestMemory memory;
    memory.commit(0x10FFF, 2); // Touches two pages.
    CHECK(memory.isCommitted(0x10000));
    CHECK(memory.isCommitted(0x11000));
    CHECK(!memory.isCommitted(0x12000));
}

void readsAndWritesLittleEndian() {
    GuestMemory memory;
    memory.commit(0x80000000, 0x1000);
    memory.write32(0x80000010, 0x11223344);
    CHECK_EQUAL(memory.read8(0x80000010), std::uint8_t(0x44));
    CHECK_EQUAL(memory.read16(0x80000012), std::uint16_t(0x1122));
    CHECK_EQUAL(memory.read32(0x80000010), 0x11223344u);

    // The translated code sees the same bytes through the host address.
    CHECK(*memory.hostPointer(0x80000010) == std::byte(0x44));
}

void copiesAndFillsBlocks() {
    GuestMemory memory;
    memory.commit(0x20000, 0x1000);
    const std::array<std::byte, 3> source = {std::byte(1), std::byte(2), std::byte(3)};
    memory.writeBytes(0x20100, source);
    std::array<std::byte, 3> copy{};
    memory.readBytes(0x20100, copy);
    CHECK(copy == source);

    memory.fill(0x20200, 16, 0xAB);
    CHECK_EQUAL(memory.read32(0x2020C), 0xABABABABu);
}

void commitKeepsExistingContents() {
    GuestMemory memory;
    memory.commit(0x30000, 0x1000);
    memory.write32(0x30000, 1234);
    memory.commit(0x30000, 0x2000);
    CHECK_EQUAL(memory.read32(0x30000), 1234u);
}

void decommitRemovesPages() {
    GuestMemory memory;
    memory.commit(0x40000, 0x2000);
    memory.write32(0x40000, 99);
    memory.decommit(0x40000, 0x1000);
    CHECK(!memory.isCommitted(0x40000));
    CHECK(memory.isCommitted(0x41000));
    memory.commit(0x40000, 0x1000);
    CHECK_EQUAL(memory.read32(0x40000), 0u);
}

// Guest pages are 4 KiB, but some hosts use bigger pages (16 KiB on Apple
// Silicon), so neighbouring guest pages can share one host page.
void neighbouringPagesAreIndependent() {
    GuestMemory memory;
    memory.commit(0x11000, 0x1000); // Not aligned to 16 KiB.
    memory.commit(0x12000, 0x1000);
    memory.write32(0x11000, 0x11111111);
    memory.write32(0x12000, 0x22222222);

    memory.decommit(0x11000, 0x1000);
    CHECK(!memory.isCommitted(0x11000));
    CHECK_EQUAL(memory.read32(0x12000), 0x22222222u);

    memory.commit(0x11000, 0x1000);
    CHECK_EQUAL(memory.read32(0x11000), 0u); // Starts as zeros again.
}

void refusesUncommittedAccess() {
    GuestMemory memory;
    CHECK(throwsGuestMemoryError([](GuestMemory& m) { m.read32(0x50000); }, memory));
    CHECK(throwsGuestMemoryError([](GuestMemory& m) { m.write8(0x50000, 1); }, memory));
    memory.commit(0x50000, 0x1000);
    // A read that runs off the end of the committed page is refused too.
    CHECK(throwsGuestMemoryError([](GuestMemory& m) { m.read32(0x50FFE); }, memory));
    CHECK(!memory.isRangeCommitted(0xFFFFFFFE, 4));
}

int main() {
    RUN_TEST(committedMemoryStartsAsZeros);
    RUN_TEST(commitRoundsToWholePages);
    RUN_TEST(readsAndWritesLittleEndian);
    RUN_TEST(copiesAndFillsBlocks);
    RUN_TEST(commitKeepsExistingContents);
    RUN_TEST(decommitRemovesPages);
    RUN_TEST(neighbouringPagesAreIndependent);
    RUN_TEST(refusesUncommittedAccess);
    return simple_test::finish();
}

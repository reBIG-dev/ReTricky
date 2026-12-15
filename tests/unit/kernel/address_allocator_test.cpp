#include "retricky/kernel/address_allocator.h"

#include "simple_test.h"

using retricky::kernel::AddressAllocator;

void allocatesLowestFreeRangeWithAlignment() {
    AddressAllocator allocator(0x10000, 0x100000);
    CHECK(allocator.allocate(0x1000, 0x10000) == 0x10000u);
    CHECK(allocator.allocate(0x1000, 0x10000) == 0x20000u);
    CHECK(allocator.allocate(0x10, 0x10) == 0x11000u); // Fits in the gap after the first.
}

void respectsLimits() {
    AddressAllocator allocator(0x10000, 0x20000);
    CHECK(!allocator.allocate(0x20000, 0x1000).has_value()); // Too big
    CHECK(allocator.allocate(0x1000, 0x1000, 0x18000) == 0x18000u);
    CHECK(allocator.allocate(0x1000, 0x1000, 0, 0x10FFF) == 0x10000u);  // Exactly fits
    CHECK(!allocator.allocate(0x1000, 0x1000, 0, 0x10FFF).has_value()); // Now full
}

void claimsAndFrees() {
    AddressAllocator allocator(0x10000, 0x100000);
    CHECK(allocator.claim(0x40000, 0x10000));
    CHECK(!allocator.claim(0x48000, 0x10000)); // Overlaps
    CHECK(!allocator.claim(0x30000, 0x10001)); // Overlaps by one byte
    CHECK(allocator.claim(0x30000, 0x10000));  // Touches but does not overlap

    const auto range = allocator.rangeContaining(0x4ABCD);
    CHECK(range.has_value());
    CHECK(range->first == 0x40000u && range->second == 0x10000u);
    CHECK(!allocator.rangeContaining(0x50000).has_value());

    CHECK_EQUAL(allocator.free(0x40000), 0x10000u);
    CHECK_EQUAL(allocator.free(0x40000), 0u);
    CHECK(allocator.claim(0x48000, 0x1000));
}

int main() {
    RUN_TEST(allocatesLowestFreeRangeWithAlignment);
    RUN_TEST(respectsLimits);
    RUN_TEST(claimsAndFrees);
    return simple_test::finish();
}

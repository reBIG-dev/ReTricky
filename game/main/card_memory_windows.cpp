// The card's memory as Windows shares it out (DXGI). See card_memory.h.

#include "card_memory.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <dxgi1_4.h>

#include <algorithm>
#include <utility>

namespace game_window {

namespace {

constexpr std::uint64_t kMegabyte = 1024 * 1024;

// Lets go of a DXGI object when done with it.
struct Releaser {
    void operator()(IUnknown* object) const {
        object->Release();
    }
};
template <typename Interface> using Owned = std::unique_ptr<Interface, Releaser>;

// The card's name as SDL gives it: UTF-8.
std::string nameOf(IDXGIAdapter1& adapter) {
    DXGI_ADAPTER_DESC1 description{};
    char name[4 * sizeof(description.Description) / sizeof(wchar_t)] = {};
    if (FAILED(adapter.GetDesc1(&description)) ||
        WideCharToMultiByte(CP_UTF8, 0, description.Description, -1, name,
                            static_cast<int>(sizeof(name)), nullptr, nullptr) == 0) {
        return {};
    }
    return name;
}

class WindowsCardMemory final : public CardMemory {
  public:
    explicit WindowsCardMemory(Owned<IDXGIAdapter3> adapter) : adapter_(std::move(adapter)) {}

    std::uint64_t reserve(std::uint64_t bytes) override {
        const DXGI_QUERY_VIDEO_MEMORY_INFO card = query(DXGI_MEMORY_SEGMENT_GROUP_LOCAL);
        // What is reserved already can be reserved again.
        const std::uint64_t most = card.AvailableForReservation + card.CurrentReservation;
        const std::uint64_t reserved = std::min(bytes, most);
        const HRESULT result =
            adapter_->SetVideoMemoryReservation(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, reserved);
        return SUCCEEDED(result) ? reserved : 0;
    }

    std::string describe() const override {
        const DXGI_QUERY_VIDEO_MEMORY_INFO card = query(DXGI_MEMORY_SEGMENT_GROUP_LOCAL);
        const DXGI_QUERY_VIDEO_MEMORY_INFO pc = query(DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL);
        return "The game uses " + megabytes(card.CurrentUsage) +
               " of the graphics card's memory (it may use " + megabytes(card.Budget) + ", " +
               megabytes(card.CurrentReservation) + " reserved) and " + megabytes(pc.CurrentUsage) +
               " of the PC's";
    }

  private:
    DXGI_QUERY_VIDEO_MEMORY_INFO query(DXGI_MEMORY_SEGMENT_GROUP group) const {
        DXGI_QUERY_VIDEO_MEMORY_INFO info{};
        if (FAILED(adapter_->QueryVideoMemoryInfo(0, group, &info))) {
            return {};
        }
        return info;
    }

    static std::string megabytes(std::uint64_t bytes) {
        return std::to_string(bytes / kMegabyte) + " MB";
    }

    Owned<IDXGIAdapter3> adapter_;
};

} // namespace

std::unique_ptr<CardMemory> CardMemory::forCard(const char* cardName) {
    IDXGIFactory1* madeFactory = nullptr;
    if (cardName == nullptr || FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&madeFactory)))) {
        return nullptr;
    }
    const Owned<IDXGIFactory1> factory(madeFactory);
    IDXGIAdapter1* found = nullptr;
    for (UINT i = 0; SUCCEEDED(factory->EnumAdapters1(i, &found)); ++i) {
        const Owned<IDXGIAdapter1> adapter(found);
        IDXGIAdapter3* newer = nullptr;
        if (nameOf(*adapter) == cardName &&
            SUCCEEDED(adapter->QueryInterface(IID_PPV_ARGS(&newer)))) {
            return std::make_unique<WindowsCardMemory>(Owned<IDXGIAdapter3>(newer));
        }
    }
    return nullptr;
}

} // namespace game_window

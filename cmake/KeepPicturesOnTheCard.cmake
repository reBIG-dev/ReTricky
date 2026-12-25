# Changes SDL's Direct3D 12 drawer so that Windows keeps what ReTricky draws
# into in the graphics card's own memory.
#
# When other programs fill that memory, Windows moves things to the PC's
# memory, and by itself it treats the whole game picture as no more important
# than any small texture. The card then reads and writes the picture through
# its connection to the PC, which is many times slower than its own memory.
# SDL has no setting for this, so its source gets one more function, which
# marks pictures that are drawn into, and buffers the card reads, as the last
# things to move.
#
# Run by Sdl3.cmake in the folder SDL was unpacked to.

set(SDL_FILE "src/gpu/d3d12/SDL_gpu_d3d12.c")
file(READ "${SDL_FILE}" SDL_SOURCE)
string(FIND "${SDL_SOURCE}" "ReTricky_KeepOnTheCard" ALREADY_CHANGED)
if(NOT ALREADY_CHANGED EQUAL -1)
    return()
endif()

function(change FIND_TEXT NEW_TEXT)
    string(FIND "${SDL_SOURCE}" "${FIND_TEXT}" FOUND)
    if(FOUND EQUAL -1)
        message(FATAL_ERROR "SDL's source is not as expected; see ${CMAKE_CURRENT_LIST_FILE}")
    endif()
    string(REPLACE "${FIND_TEXT}" "${NEW_TEXT}" SDL_SOURCE "${SDL_SOURCE}")
    set(SDL_SOURCE "${SDL_SOURCE}" PARENT_SCOPE)
endfunction()

# The new function, before the first one that uses it.
change([[static D3D12Texture *D3D12_INTERNAL_CreateTexture(]] [[
// Added by ReTricky (cmake/KeepPicturesOnTheCard.cmake).
static void ReTricky_KeepOnTheCard(D3D12Renderer *renderer, ID3D12Resource *resource)
{
#if !(defined(SDL_PLATFORM_XBOXONE) || defined(SDL_PLATFORM_XBOXSERIES))
    static const IID deviceId = { 0x77acce80, 0x638e, 0x4e65, { 0x88, 0x95, 0xc1, 0xf2, 0x33, 0x86, 0x86, 0x3e } };
    ID3D12Device1 *device = NULL;
    ID3D12Pageable *pageable = (ID3D12Pageable *)resource;
    D3D12_RESIDENCY_PRIORITY priority = D3D12_RESIDENCY_PRIORITY_MAXIMUM;
    if (FAILED(ID3D12Device_QueryInterface(renderer->device, D3D_GUID(deviceId), (void **)&device))) {
        return; // A version of Windows without this.
    }
    if (FAILED(ID3D12Device1_SetResidencyPriority(device, 1, &pageable, &priority))) {
        priority = D3D12_RESIDENCY_PRIORITY_HIGH;
        ID3D12Device1_SetResidencyPriority(device, 1, &pageable, &priority);
    }
    ID3D12Device1_Release(device);
#endif
}

static D3D12Texture *D3D12_INTERNAL_CreateTexture(]])

change([[    texture->resource = handle;

    // Create the SRV if applicable]] [[    texture->resource = handle;
    if (createinfo->usage & (SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET)) {
        ReTricky_KeepOnTheCard(renderer, handle);
    }

    // Create the SRV if applicable]])

change([[    buffer->handle = handle;
]] [[    buffer->handle = handle;
    if (heapProperties.Type == D3D12_HEAP_TYPE_DEFAULT) {
        ReTricky_KeepOnTheCard(renderer, handle);
    }
]])

file(WRITE "${SDL_FILE}" "${SDL_SOURCE}")

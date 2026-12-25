# Changes SDL's Direct3D 12 drawer so that a picture with many draws is drawn
# whole.
#
# Direct3D 12 keeps what the draws read in two lists in the graphics card's
# reach: one of textures and buffers, one of samplers (how a texture is read).
# The list of samplers has 2048 places. SDL uses new places each time a draw
# has other textures than the one before, though the samplers are nearly
# always the same few. A busy race picture runs out, and SDL then starts two
# new lists in the middle of it. It does not tell the draws that follow where
# their vertices are in the new lists, so they read the wrong data.
#
# With this change SDL uses the places of samplers it has listed before again,
# so the list does not run out. Should it still do so, everything the next
# draw reads is put in the new lists.
#
# Run by Sdl3.cmake in the folder SDL was unpacked to.

set(SDL_FILE "src/gpu/d3d12/SDL_gpu_d3d12.c")
file(READ "${SDL_FILE}" SDL_SOURCE)
string(FIND "${SDL_SOURCE}" "ReTricky_FindSamplers" ALREADY_CHANGED)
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

# What a list remembers: the groups of samplers in it, and where they start.
change([[struct D3D12DescriptorHeap
{]] [[// Added by ReTricky (cmake/ReuseSamplers.cmake).
#define RETRICKY_SAMPLER_GROUPS 128
typedef struct ReTricky_SamplerGroup
{
    Uint32 count;
    D3D12_CPU_DESCRIPTOR_HANDLE samplers[MAX_TEXTURE_SAMPLERS_PER_STAGE];
    D3D12_GPU_DESCRIPTOR_HANDLE start;
} ReTricky_SamplerGroup;

struct D3D12DescriptorHeap
{
    Uint32 samplerGroupCount; // Added by ReTricky, with the line below.
    ReTricky_SamplerGroup samplerGroups[RETRICKY_SAMPLER_GROUPS];
]])

# A list that is started anew holds none.
change([[    heap->currentDescriptorIndex = 0;
]] [[    heap->currentDescriptorIndex = 0;
    heap->samplerGroupCount = 0;
]])

change([[static void D3D12_INTERNAL_WriteGPUDescriptors(]] [[// Added by ReTricky (cmake/ReuseSamplers.cmake).
//
// The group of these samplers in the list, or NULL if it is not there.
static ReTricky_SamplerGroup *ReTricky_FindSamplers(
    D3D12DescriptorHeap *heap,
    const D3D12_CPU_DESCRIPTOR_HANDLE *samplers,
    Uint32 count)
{
    for (Uint32 i = 0; i < heap->samplerGroupCount; i += 1) {
        ReTricky_SamplerGroup *group = &heap->samplerGroups[i];
        if (group->count == count && SDL_memcmp(group->samplers, samplers, count * sizeof(*samplers)) == 0) {
            return group;
        }
    }
    return NULL;
}

static void ReTricky_RememberSamplers(
    D3D12DescriptorHeap *heap,
    const D3D12_CPU_DESCRIPTOR_HANDLE *samplers,
    Uint32 count,
    D3D12_GPU_DESCRIPTOR_HANDLE start)
{
    ReTricky_SamplerGroup *group;
    if (heap->samplerGroupCount == RETRICKY_SAMPLER_GROUPS) {
        return;
    }
    group = &heap->samplerGroups[heap->samplerGroupCount];
    group->count = count;
    SDL_memcpy(group->samplers, samplers, count * sizeof(*samplers));
    group->start = start;
    heap->samplerGroupCount += 1;
}

// Starts new lists if one draw might not fit in the present ones. Everything
// the draw reads then has to be listed again.
static void ReTricky_MakeRoomForDraw(D3D12CommandBuffer *commandBuffer)
{
    const Uint32 mostSamplers = 2 * MAX_TEXTURE_SAMPLERS_PER_STAGE;
    const Uint32 mostViews = 2 * (MAX_TEXTURE_SAMPLERS_PER_STAGE + MAX_STORAGE_TEXTURES_PER_STAGE + MAX_STORAGE_BUFFERS_PER_STAGE);
    const D3D12DescriptorHeap *views = commandBuffer->gpuDescriptorHeaps[D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV];
    const D3D12DescriptorHeap *samplers = commandBuffer->gpuDescriptorHeaps[D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER];
    if (views->currentDescriptorIndex + mostViews <= views->maxDescriptors &&
        samplers->currentDescriptorIndex + mostSamplers <= samplers->maxDescriptors) {
        return;
    }
    D3D12_INTERNAL_SetGPUDescriptorHeaps(commandBuffer);
    commandBuffer->needVertexSamplerBind = true;
    commandBuffer->needVertexStorageTextureBind = true;
    commandBuffer->needVertexStorageBufferBind = true;
    commandBuffer->needFragmentSamplerBind = true;
    commandBuffer->needFragmentStorageTextureBind = true;
    commandBuffer->needFragmentStorageBufferBind = true;
}

static void D3D12_INTERNAL_WriteGPUDescriptors(]])

change([[    // FIXME: need to error on overflow
]] [[    if (heapType == D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER) { // Added by ReTricky.
        const ReTricky_SamplerGroup *group = ReTricky_FindSamplers(heap, resourceDescriptorHandles, resourceHandleCount);
        if (group != NULL) {
            *gpuBaseDescriptor = group->start;
            return;
        }
    }

    // FIXME: need to error on overflow
]])

change([[            gpuHeapCpuHandle.ptr += heap->descriptorSize;
        }
    }
]] [[            gpuHeapCpuHandle.ptr += heap->descriptorSize;
        }
    }
    if (heapType == D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER) { // Added by ReTricky.
        ReTricky_RememberSamplers(heap, resourceDescriptorHandles, resourceHandleCount, *gpuBaseDescriptor);
    }
]])

change([[    D3D12_CPU_DESCRIPTOR_HANDLE cpuHandles[MAX_TEXTURE_SAMPLERS_PER_STAGE];
    D3D12_GPU_DESCRIPTOR_HANDLE gpuDescriptorHandle;
    D3D12_VERTEX_BUFFER_VIEW]] [[    ReTricky_MakeRoomForDraw(commandBuffer); // Added by ReTricky.

    D3D12_CPU_DESCRIPTOR_HANDLE cpuHandles[MAX_TEXTURE_SAMPLERS_PER_STAGE];
    D3D12_GPU_DESCRIPTOR_HANDLE gpuDescriptorHandle;
    D3D12_VERTEX_BUFFER_VIEW]])

file(WRITE "${SDL_FILE}" "${SDL_SOURCE}")

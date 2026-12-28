# Changes SDL's Metal drawer (macOS) so that shaders calculate as they are written.
#
# Metal by default lets its shader compiler assume that no number is infinite, and
# reorder sums. The game's vertex programs do divide by zero, and ReTricky's shaders
# handle what comes out as the Xbox's graphics chip did. SDL has no setting for this.
#
# Run by Sdl3.cmake in the folder SDL was unpacked to.

set(SDL_FILE "src/gpu/metal/SDL_gpu_metal.m")
file(READ "${SDL_FILE}" SDL_SOURCE)
string(FIND "${SDL_SOURCE}" "Added by ReTricky" ALREADY_CHANGED)
if(NOT ALREADY_CHANGED EQUAL -1)
    return()
endif()

set(FIND_TEXT [[        library = [renderer->device
            newLibraryWithSource:codeString
                         options:nil
]])
set(NEW_TEXT [[        // Added by ReTricky (cmake/ExactShaderMaths.cmake).
        MTLCompileOptions *exactMaths = [[MTLCompileOptions alloc] init];
        exactMaths.fastMathEnabled = NO;
        library = [renderer->device
            newLibraryWithSource:codeString
                         options:exactMaths
]])
string(FIND "${SDL_SOURCE}" "${FIND_TEXT}" FOUND)
if(FOUND EQUAL -1)
    message(FATAL_ERROR "SDL's source is not as expected; see ${CMAKE_CURRENT_LIST_FILE}")
endif()
string(REPLACE "${FIND_TEXT}" "${NEW_TEXT}" SDL_SOURCE "${SDL_SOURCE}")

file(WRITE "${SDL_FILE}" "${SDL_SOURCE}")

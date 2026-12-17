"""Compiles ReTricky's shaders for every GPU interface SDL3 can use.

The shaders are written in HLSL (game/shaders/*.hlsl). SDL_shadercross turns
each one into SPIR-V (Vulkan), DXIL (Direct3D 12) and MSL (Metal), written to
game/shaders/compiled/. The compiled files are kept in the repository, so a
normal build needs none of these tools: run this only after changing a shader.

Usage: python tools/shaders/compile_shaders.py [path to shadercross]

shadercross must be able to find its DirectX Shader Compiler and SPIRV-Cross
libraries (on Linux, through LD_LIBRARY_PATH).
"""

import pathlib
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
SHADERS = ROOT / "game" / "shaders"
COMPILED = SHADERS / "compiled"

# Output format name given to shadercross, and the file extension used.
FORMATS = [("SPIRV", "spv"), ("DXIL", "dxil"), ("MSL", "msl")]


def main() -> int:
    shadercross = sys.argv[1] if len(sys.argv) > 1 else "shadercross"
    COMPILED.mkdir(exist_ok=True)
    for source in sorted(SHADERS.glob("*.hlsl")):
        name = source.name.removesuffix(".hlsl")  # For example screen.vert.
        stage = "vertex" if name.endswith(".vert") else "fragment"
        for format_name, extension in FORMATS:
            output = COMPILED / f"{name}.{extension}"
            command = [shadercross, str(source), "--source", "HLSL", "--dest", format_name,
                       "--stage", stage, "--output", str(output)]
            print(" ".join(command))
            if subprocess.run(command).returncode != 0:
                print(f"Could not compile {source.name} to {format_name}")
                return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())

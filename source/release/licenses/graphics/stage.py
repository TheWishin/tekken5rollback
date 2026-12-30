# SPDX-License-Identifier: GPL-3.0-or-later
"""Collect the graphics notices locally. Run --check-only for an in-memory audit."""

import argparse
import hashlib
from pathlib import Path


# The first seven names also appear in tools/player/release_notices.py.
# Require the same bytes if the packager already staged these files.
FILES = {
    "IronGS-Apache-2.0.txt": ("read/t4nr_030_source/irongs/LICENSE", "8ada45cd9f843acf64e4722ae262c622a2b3b3007c7310ef36ac1061a30f6adb"),
    "IronGS-NOTICE.txt": ("read/t4nr_030_source/irongs/NOTICE", "394e2a13b01a426ef08c8ba92e4c4aa6a3c0f48c20248b1ecc2252d0ce3259c3"),
    "Engine-THIRD-PARTY.txt": ("read/t4nr_030_source/licenses/Engine-THIRD-PARTY.txt", "bd2d6d31d91f28d036e915321395ab475ca661e00e5141b93c5da0a7795e8a2b"),
    "SDL3-Zlib.txt": ("work/ext/SDL3/LICENSE.txt", "f4c406cd23df8e2ea3e8bb1af62f15cb6b2439e4e5385828cf90301baea4d944"),
    "DirectXShaderCompiler.txt": ("read/t4nr_030_source/licenses/DirectXShaderCompiler.txt", "12e7f80f489b209e7161327133a3b640b2291ca354891cea4a0711899691aafc"),
    "SPIRV-Cross.txt": ("work/ext/SPIRV-Cross/LICENSE", "cfc7749b96f63bd31c3c42b5c471bf756814053e847c10f3eb003417bc523d30"),
    "Vulkan-Headers.txt": ("work/ext/Vulkan-Headers/LICENSE.md", "a2d4407962c909f84807774cbfe9fad05a1ebe972472c08ed5ad43d482afd288"),
    "glslang.txt": ("work/ext/glslang/LICENSE.txt", "7d4c1655be3a4d99e8a4859335e28c8950f2e7f72dcf3eed3379846120f5bf47"),
}

# Each entry identifies a *comment*, never an entire source file.
COMMENTS = {
    "include/SDL3/SDL_opengl.h": "Mesa 3-D graphics library",
    "include/SDL3/SDL_vulkan.h": "Copyright (C) 2017",
    "src/video/khronos/KHR/khrplatform.h": "Copyright (c) 2008",
    "src/video/khronos/vulkan/vulkan.h": "Copyright 2015",
    "src/video/khronos/vulkan/vk_layer.h": "Copyright 2015",
    "src/video/khronos/vulkan/vk_platform.h": "Copyright 2014",
    "src/video/khronos/EGL/egl.h": "Copyright 2013",
    "src/video/khronos/EGL/eglplatform.h": "Copyright 2007",
    "src/video/khronos/GLES2/gl2.h": "Copyright 2013",
    "src/video/khronos/GLES2/gl2platform.h": "Copyright 2017",
    "src/video/directx/d3d12.h": "Licensed under the MIT",
    "src/video/openvr/openvr_capi.h": "Copyright (c) 2015",
    "src/video/SDL_rotate.c": "Original copyright follows",
    "src/video/stb_image.h": "ALTERNATIVE A - MIT License",
    "src/video/miniz.h": "This is free and unencumbered software",
    "src/joystick/controller_list.h": "Copyright (C) Valve",
    "src/joystick/hidapi/steam/controller_constants.h": "Copyright (C) 2021",
    "src/joystick/hidapi/steam/controller_structs.h": "Copyright (C) 2020",
    "src/joystick/hidapi/SDL_hidapi_lg4ff.c": "Copyright (C) 2025",
    "src/joystick/hidapi/SDL_hidapi_sinput.c": "Copyright (C) 2025",
    "src/joystick/hidapi/SDL_hidapi_steamdeck.c": "Copyright (C) 2023",
    "src/joystick/hidapi/SDL_hidapi_zuiki.c": "Copyright (C) 2025",
    "src/joystick/windows/SDL_rawinputjoystick.c": "Copyright (C) 2026",
    "src/haptic/hidapi/SDL_hidapihaptic_lg4ff.c": "Copyright (C) 2025",
    "src/haptic/hidapi/SDL_hidapihaptic.c": "Copyright (C) 2025",
    "src/render/SDL_render_debug_font.h": "font8_8.asm",
    "src/stdlib/SDL_qsort.c": "Copyright (c) 1998",
    "src/stdlib/SDL_strtokr.c": "The code was under CC0",
    "src/libm/math_private.h": "Developed at SunPro",
    "src/libm/s_isinf.c": "Public domain.",
    "src/libm/s_isinff.c": "Public domain.",
    "src/events/imKStoUCS.c": "Copyright (C) 2003",
}


def collect(references):
    result = {}
    for name, (relative, expected) in FILES.items():
        data = (references / relative).read_bytes()
        if hashlib.sha256(data).hexdigest() != expected:
            raise ValueError(f"Review changed licence input {relative}")
        result[name] = data
    ext = references / "work/ext"
    sections = ["Additional SDL3 notices, including optional and source-only parts."]
    for path, marker in COMMENTS.items():
        text = (ext / "SDL3" / path).read_text(encoding="utf-8")
        at = text.index(marker)
        start = text.rindex("/*", 0, at)
        stop = text.index("*/", at) + 2
        block = text[start:stop]
        if block.count("*/") != 1 or len(block) > 4000:
            raise ValueError(f"Review changed comment in {path}")
        sections.append(path + "\n" + block)
    sections.append("MIT terms for the MIT header notices above\n\n" +
                    (ext / "Vulkan-Headers/LICENSES/MIT.txt").read_text(encoding="utf-8"))
    casefold = ext / "SDL3/build-scripts/casefolding.txt"
    sections.append("SDL Unicode case folding data\n" +
                    "\n".join(casefold.read_text(encoding="utf-8").splitlines()[:5]))
    sections.append(Path(__file__).with_name("Unicode-3.0.txt").read_text(encoding="utf-8"))
    result["SDL3-Additional.txt"] = ("\n\n".join(sections) + "\n").encode("utf-8")
    if hashlib.sha256(result["SDL3-Additional.txt"]).hexdigest() != (
        "820fc6a677e4c57b25863259365a53547575d3f48d238240a07650595e8fc248"
    ):
        raise ValueError("Review changed SDL3 or Vulkan header notices")
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--references", type=Path, required=True)
    parser.add_argument("--dest", type=Path)
    parser.add_argument("--check-only", action="store_true")
    parser.add_argument("--source", help="Accepted for the common staging interface")
    parser.add_argument("--t4", help="Accepted for the common staging interface")
    args = parser.parse_args()
    if not args.dest and not args.check_only:
        parser.error("--dest is required when staging")
    try:
        files = collect(args.references)
        if args.dest:
            out = args.dest / "licenses"
            for name, data in files.items():
                target = out / name
                if target.exists() and target.read_bytes() != data:
                    raise ValueError(f"Conflicting graphics notice {name}")
            if not args.check_only:
                out.mkdir(parents=True, exist_ok=True)
                for name, data in files.items():
                    if not (out / name).exists():
                        with (out / name).open("xb") as stream:
                            stream.write(data)
    except (OSError, ValueError) as error:
        parser.exit(1, f"Graphics notice check failed: {error}\n")
    print(f"Graphics notices: {len(files)} files, {len(COMMENTS)} embedded notices, "
          f"{sum(map(len, files.values()))} bytes. " +
          ("Inputs checked." if args.check_only else "Staged."))


if __name__ == "__main__":
    main()

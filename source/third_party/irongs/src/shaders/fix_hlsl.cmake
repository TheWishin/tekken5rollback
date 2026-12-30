# SPDX-License-Identifier: Apache-2.0
#
# SPIRV-Cross leaves the push constants without a register (DXC would then give them b0 in one stage and b1 in another): they
# are b1 here. Textures are read through plain views: only the images the interlock protects stay rasterizer ordered.
# Usage: cmake -DIN=<raw.hlsl> -DOUT=<fixed.hlsl> -P fix_hlsl.cmake
file(READ "${IN}" text)
string(REGEX REPLACE "cbuffer ([A-Za-z_0-9]+)\n" "cbuffer \\1 : register(b1, space0)\n" text "${text}")
string(REPLACE "RasterizerOrderedTexture2D<uint> hw_texels" "RWTexture2D<uint> hw_texels" text "${text}")
file(WRITE "${OUT}" "${text}")

# SPDX-License-Identifier: Apache-2.0
#
# G5: what SPIRV-Cross writes for Shader Model 5.0, as Direct3D 11 takes it. The push constants are the constant buffer b1. The
# speculative depth read (hw_depth_peek) goes through the depth image's own view: two unordered access slots cannot hold one
# image. ORDERED: the frame and depth are rasterizer ordered (an adapter that has them), everything else is the same shader.
# Usage: cmake -DIN=<raw.hlsl> -DOUT=<fixed.hlsl> [-DORDERED=ON] -P fix_hlsl11.cmake
file(READ "${IN}" text)
string(REGEX REPLACE "cbuffer ([A-Za-z_0-9]+)\n" "cbuffer \\1 : register(b1)\n" text "${text}")
string(REGEX REPLACE "RWTexture2D<uint> hw_depth_peek : register\\(u5\\);" "" text "${text}")
string(REPLACE "hw_depth_peek" "hw_depth" text "${text}")
if(ORDERED)
    foreach(image frame depth)
        string(REPLACE "RWTexture2D<uint> hw_${image} " "RasterizerOrderedTexture2D<uint> hw_${image} " text "${text}")
    endforeach()
endif()
file(WRITE "${OUT}" "${text}")

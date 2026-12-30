// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
//
// G5: an image of 32-bit words a shader only reads. Vulkan and Direct3D 12 read it through a storage image. Direct3D 11 (IRONGS_SM5)
// does not let one image be in two unordered access slots of a draw, and reads it through a shader resource view, which of these
// words (a R8G8B8A8 typeless image) is the four bytes.
#if IRONGS_SM5
#define HW_READ_IMAGE(slot, name) layout(set = 0, binding = slot) uniform utexture2D name
uvec4 hw_word_of(uvec4 bytes) { return uvec4(bytes.x | (bytes.y << 8) | (bytes.z << 16) | (bytes.w << 24), 0u, 0u, 1u); }
#define HW_READ(name, at) hw_word_of(texelFetch(name, at, 0))
#define HW_READ_SIZE(name) textureSize(name, 0)
#else
#define HW_READ_IMAGE(slot, name) layout(set = 0, binding = slot, r32ui) uniform readonly uimage2D name
#define HW_READ(name, at) imageLoad(name, at)
#define HW_READ_SIZE(name) imageSize(name)
#endif

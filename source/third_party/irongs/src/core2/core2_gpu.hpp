// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 João Alano and GT4Recomp contributors.
// Written from docs/hw-renderer-spec/CORE2-SPEC.md and CORE2-DESIGN.md (TASK-027 core rewrite), clean room
// (decision 0070).
//
// The GPU side of CORE2. Every target is one r32ui storage image of GS words at the internal scale (colour and depth
// alike); nothing is kept at 1x. Draws use the existing vertex and uber pixel shaders (blending, depth, alpha test,
// DATE, dither and fog in the shader on storage images). Compute passes patch native rectangles from GS memory into
// a target (4.1), reduce a target to 1x words for a readback (4.2), run the game's channel-shuffle hook (7.2) and merge the
// display (5.3). Work is recorded into one command buffer and submitted at the end of a frame, or earlier when the CPU
// needs a result. The public header stays Vulkan-free.
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "../writeback/hw_gs_writeback_gpu.hpp"
#include "gs_device.hpp"
#include "coregs/profile.h"

namespace coregs::core2 {

// IronVKGS: the Vulkan GsDevice. The renderer reaches it only through GsDevice (gs_device.hpp).
class Gpu final : public GsDevice {
public:
    Gpu();
    ~Gpu();
    Gpu(const Gpu &) = delete;
    Gpu &operator=(const Gpu &) = delete;

    // `scale` is the internal scale s; `shift` the 06.3 half-pixel shift factor of the vertex stage.
    bool Init(const gpu::VulkanHandles &handles, RasterScale scale, float shift, std::string &error);
    // The game profile (rules and shader variants). Set before Init; the generic profile is the default.
    void SetProfile(const coregs::GameProfile &profile);
    bool Ready() const override;
    // IN-507: compiles what the shader cache (COREGS_HW_SHADER_CACHE) lacks. Returns at once when it is ready for these shaders,
    // this card and this driver, without calling `progress`; otherwise `progress` gets (done, total), starting at 0. False
    // when there is no cache to prepare.
    using ShaderProgress = core2::ShaderProgress;
    bool PrepareShaders(const ShaderProgress &progress, std::string &error) override;
    // TASK-170: what the compile guard read at the start (variants quarantined on this card and driver after a run died
    // inside their compile; prepares one variant at a time after a parallel prepare died).
    using ShaderGuardState = core2::ShaderGuardState;
    ShaderGuardState ShaderGuard() const override;
    // IN-431: true on an integrated GPU (its images live in system memory shared with the game); the image budgets
    // are smaller there.
    bool Integrated() const override;
    std::uint64_t LocalBudget() const override;
    // True when the profile asked to drop its full-screen effect pass (for the effects log line).
    bool EffectPassSkipped() const override;
    RasterScale Scale() const override;
    std::uint32_t MaxNativeSide() const override;  // the largest native side an image can have at this scale

    // Images of `nativeWidth` x `nativeHeight` GS pixels (the image is that size times s; `scaled` false: 1x).
    // New images are cleared to zero.
    ImageId CreateImage(std::uint32_t nativeWidth, std::uint32_t nativeHeight, bool scaled, std::string &error) override;
    // Grows an image (1.4): a new image of the new size gets the old content copied across at scale.
    bool GrowImage(ImageId id, std::uint32_t nativeWidth, std::uint32_t nativeHeight, std::string &error) override;
    void DestroyImage(ImageId id) override;  // released once the GPU is done with it
    void ImageSize(ImageId id, std::uint32_t &nativeWidth, std::uint32_t &nativeHeight) const override;
    bool CopyShifted(ImageId from, ImageId to, std::int32_t dx, std::int32_t dy, std::string &error) override;
    // Copies a native rectangle of one image into another at the same position, at scale (2.4a, same format class).
    bool CopyImage(ImageId from, ImageId to, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1,
                   std::string &error) override;

    // Texture atlas (1x, decoded RGBA8 texels from GS memory). Allocate returns false when the atlas is full; the
    // caller then forgets every cached place and calls ResetAtlas.
    bool AllocateAtlas(std::uint32_t width, std::uint32_t height, std::uint32_t &x, std::uint32_t &y) override;
    void ResetAtlas() override;
    bool UploadAtlas(std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height,
                     const std::uint32_t *texels, std::string &error) override;
    // Writes width x height texels (row-major) at the origin of a 1x image.
    bool UploadImage(ImageId id, std::uint32_t width, std::uint32_t height, const std::uint32_t *texels,
                     std::string &error) override;

    bool Draw(const DrawBatch &batch, std::string &error) override;

    // The GPU copy of GS memory (the GLM, 4 MiB) that textures are decoded from (3.7): byte ranges of `memory`
    // (offset, size) copied into it.
    bool UploadGlm(const std::uint8_t *memory, const std::vector<std::pair<std::uint32_t, std::uint32_t>> &ranges,
                   std::string &error) override;
    // Decodes a texture from the GLM into a 1x image (texel (0, 0) at its origin): stored words for direct formats
    // (the pixel shader expands CT16/CT24), RGBA8 through `palette` (256 entries) for indexed ones.
    bool DecodeTexture(ImageId id, std::uint32_t bp, std::uint32_t bw, std::uint32_t psm, std::uint32_t width,
                       std::uint32_t height, const std::uint32_t *palette, std::string &error, std::uint32_t originX = 0,
                       std::uint32_t originY = 0) override;
    // IN-422: the next DecodeTexture or DecodeTextureGpuClut reads GS memory pages [firstPage, firstPage + pageCount)
    // (modulo 512) from `memory` (the CPU copy, current for them) instead of the GLM. Cleared by that decode.
    void SetDecodeWindow(const std::uint8_t *memory, std::uint32_t firstPage, std::uint32_t pageCount) override;
    // S3: GPU cost map of the commands recorded between ProfileStart and ProfileReport (each isolated and timed).
    bool ProfileStart(std::string &error) override;
    bool ProfileReport(std::string &error) override;
    // IN-408: the same decode, indexed formats expanded through the GPU CLUT buffer.
    bool DecodeTextureGpuClut(ImageId id, std::uint32_t bp, std::uint32_t bw, std::uint32_t psm, std::uint32_t width,
                              std::uint32_t height, const GpuPalette &palette, std::string &error,
                              std::uint32_t originX = 0, std::uint32_t originY = 0) override;

    // IN-408: the GPU copy of the CLUT buffer (512 halfwords, one per uint). ClutFromTarget records a CLUT load
    // read from target image `target` (GLM current for the entries outside it); WriteClut records halfwords
    // [first, first + count) from the CPU CLUT unit; ReadClut submits, waits and returns all 512.
    bool ClutFromTarget(ImageId target, const ClutTargetLoad &load, std::string &error) override;
    // IN-409: row `row` of 1x palette image `palettes` (256 wide) from the GPU CLUT, expanded for a texture of format
    // `psm` (16 or 256 entries) with `palette`'s CPSM, CSA and TEXA.
    bool PaletteRowFromGpuClut(ImageId palettes, std::uint32_t row, std::uint32_t psm, const GpuPalette &palette,
                               std::string &error) override;
    bool WriteClut(std::uint32_t first, std::uint32_t count, const std::uint16_t *halfwords, std::string &error) override;
    bool ReadClut(std::uint16_t halfwords[512], std::string &error) override;
    // IN-408: writes the native rectangle (inclusive) of 32-bit colour target `id` into the GLM at the target's own
    // CT32 addresses (base `tbp` in blocks, width `tbw` in pages); `fullWord` false keeps the GLM's top bytes.
    bool MaterializeTarget(ImageId id, std::uint32_t psm, std::uint32_t tbp, std::uint32_t tbw, std::int32_t x0, std::int32_t y0,
                           std::int32_t x1, std::int32_t y1, bool fullWord, std::string &error) override;

    // 4.1: native rectangle (inclusive) of stored words, row-major, written into the image at scale; `mask` selects
    // the bits written.
    bool Patch(ImageId id, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1,
               const std::vector<std::uint32_t> &words, std::uint32_t mask, std::string &error) override;
    // 4.1 from the GLM: the rectangle read on the GPU in (bp, bw, psm) addressing (UploadGlm first).
    bool PatchFromGlm(ImageId id, std::uint32_t bp, std::uint32_t bw, std::uint32_t psm, std::int32_t x0,
                      std::int32_t y0, std::int32_t x1, std::int32_t y1, std::uint32_t mask, std::string &error) override;
    // 4.2: the native rectangle (inclusive) reduced to 1x stored words (submits and waits).
    bool Reduce(ImageId id, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1,
                std::vector<std::uint32_t> &words, std::string &error) override;
    // IN-429: several reductions in one submission and one wait; `words[i]` receives request i. False with an empty
    // error when the requests do not fit the readback buffer together (the caller reduces them one by one).
    using ReduceRequest = core2::ReduceRequest;
    bool ReduceMany(const std::vector<ReduceRequest> &requests, std::vector<std::vector<std::uint32_t>> &words,
                    std::string &error) override;
    // IN-439 (performance mode, decision 0073): a reduction recorded with the work in flight and no wait. `ticket`
    // names its result; TakeReduced copies the words once the submission that carries it has completed and returns
    // false until then. Both return false with an empty error when they cannot (no free result slot, a rectangle
    // larger than a slot, an unknown ticket); a non-empty error is a failure.
    bool ReduceLater(ImageId id, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1,
                     std::uint32_t &ticket, std::string &error) override;
    bool StoreLater(ImageId id, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, std::string &error) override;
    bool TakeStore(std::vector<std::uint32_t> &words, std::string &error) override;
    bool TakeReduced(std::uint32_t ticket, std::vector<std::uint32_t> &words, std::string &error) override;
    // 7.2: the game's channel-shuffle hook over the image's native rectangle [0, width) x [0, height).
    bool Tone(ImageId id, std::uint32_t nativeWidth, std::uint32_t nativeHeight, const std::uint32_t palette[256],
              std::string &error) override;

    // 5.3: the display merge. `words` is the compose push block (28 words, core2_compose.comp); sources are the
    // images of circuits 1 and 2 (kNoImage: not shown). The result is the display image (RGBA8 words, GENERAL).
    bool Compose(const std::uint32_t words[28], ImageId sourceA, ImageId sourceB, std::uint32_t outWidth,
                 std::uint32_t outHeight, std::string &error) override;
    std::uint64_t DisplayImage() const override;  // VkImage
    // 13.4 at scale (IN-405): deinterlaces the top-left step.width x step.height pixels of the display image in
    // place with the old core's kernel and step (hw_deinterlace_scaled.comp: the display image is first copied into
    // history entry `current`). The history images (four merge images, the woven image, the last adaptive output)
    // follow the display size; the caller keeps which entry holds which field.
    bool Deinterlace(const gpu::GpuDrawer::DeinterlaceStep &step, std::string &error) override;
    // 13.5 (IN-376, IN-405 in core 2): FXAA of the display image's top-left width x height pixels into the FXAA image.
    bool Fxaa(std::uint32_t width, std::uint32_t height, std::string &error) override;
    // IN-432: the composed frame (`fromFxaa`: the FXAA output) of width x height resampled to outWidth x outHeight
    // (core2_present_scale.comp: Lanczos-2 per axis, or FSR1 EASU when both axes grow), then FSR1 RCAS when
    // `sharpness` > 0 (exp2(-stops)). The result is PresentImage().
    bool PresentScale(bool fromFxaa, std::uint32_t width, std::uint32_t height, std::uint32_t outWidth,
                      std::uint32_t outHeight, float sharpness, std::uint32_t picture, std::string &error) override;
    std::uint64_t PresentImage() const override;  // VkImage
    std::uint64_t FxaaImage() const override;  // VkImage
    // `fxaa`: read the FXAA image instead of the display image.
    bool ReadDisplay(std::uint32_t width, std::uint32_t height, std::vector<std::uint32_t> &pixels, std::string &error,
                     bool presentScaled,
                     bool fxaa = false) override;
    // Diagnostics: the top-left width x height words of an image (submits and waits).
    bool ReadImage(ImageId id, std::uint32_t width, std::uint32_t height, std::vector<std::uint32_t> &words,
                   std::string &error) override;

    bool Submit(bool wait, std::string &error) override;
    // TASK-178: batches per mid-frame submission, and after a waited submission (0: the rule is off).
    std::uint32_t SubmitEvery() const override;
    std::uint32_t SubmitAfterWait() const override;
    const Core2GpuStats &Stats() const override;
    // Diagnostics: cumulative full barriers as " label[/kind]=count" (the command that needed one and its hazard).
    std::string BarrierReport() const override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace coregs::core2

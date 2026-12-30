// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 IronGS Core contributors
//
// G4: IronDX12GS, the Direct3D 12 GsDevice. What the GS means (the words the shaders get, which draws may take which path,
// which primitives may share a pixel) comes from core2_draw_rules.hpp, the same code IronVKGS runs, and the shaders are the
// same GLSL sources built to DXIL. This class only says how Direct3D 12 does it.
#pragma once

#include <memory>

#include "../hw_dx12_device.hpp"
#include "coregs/profile.h"
#include "gs_device.hpp"

namespace coregs::core2 {

class GpuDx12 final : public GsDevice {
public:
  GpuDx12();
  ~GpuDx12() override;
  GpuDx12(const GpuDx12 &) = delete;
  GpuDx12 &operator=(const GpuDx12 &) = delete;

  // As Gpu::Init and Gpu::SetProfile (IronVKGS). The device outlives this object.
  bool Init(const coregs::dx12::Handles &handles, RasterScale scale, float shift, std::string &error);
  void SetProfile(const coregs::GameProfile &profile);

  // GsDevice. The image handles for presentation are ID3D12Resource pointers, in layout DIRECT_QUEUE_COMMON.
  bool Ready() const override;
  bool PrepareShaders(const ShaderProgress &progress, std::string &error) override;
  ShaderGuardState ShaderGuard() const override;
  bool Integrated() const override;
  std::uint64_t LocalBudget() const override;
  bool EffectPassSkipped() const override;
  RasterScale Scale() const override;
  std::uint32_t MaxNativeSide() const override;
  ImageId CreateImage(std::uint32_t nativeWidth, std::uint32_t nativeHeight, bool scaled, std::string &error) override;
  bool GrowImage(ImageId id, std::uint32_t nativeWidth, std::uint32_t nativeHeight, std::string &error) override;
  void DestroyImage(ImageId id) override;
  void ImageSize(ImageId id, std::uint32_t &nativeWidth, std::uint32_t &nativeHeight) const override;
  bool CopyShifted(ImageId from, ImageId to, std::int32_t dx, std::int32_t dy, std::string &error) override;
  bool CopyImage(ImageId from, ImageId to, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, std::string &error) override;
  bool AllocateAtlas(std::uint32_t width, std::uint32_t height, std::uint32_t &x, std::uint32_t &y) override;
  void ResetAtlas() override;
  bool UploadAtlas(std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height, const std::uint32_t *texels, std::string &error) override;
  bool UploadImage(ImageId id, std::uint32_t width, std::uint32_t height, const std::uint32_t *texels, std::string &error) override;
  bool Draw(const DrawBatch &batch, std::string &error) override;
  bool UploadGlm(const std::uint8_t *memory, const std::vector<std::pair<std::uint32_t, std::uint32_t>> &ranges, std::string &error) override;
  bool DecodeTexture(ImageId id, std::uint32_t bp, std::uint32_t bw, std::uint32_t psm, std::uint32_t width, std::uint32_t height, const std::uint32_t *palette, std::string &error, std::uint32_t originX = 0, std::uint32_t originY = 0) override;
  void SetDecodeWindow(const std::uint8_t *memory, std::uint32_t firstPage, std::uint32_t pageCount) override;
  bool ProfileStart(std::string &error) override;
  bool ProfileReport(std::string &error) override;
  bool DecodeTextureGpuClut(ImageId id, std::uint32_t bp, std::uint32_t bw, std::uint32_t psm, std::uint32_t width, std::uint32_t height, const GpuPalette &palette, std::string &error, std::uint32_t originX = 0, std::uint32_t originY = 0) override;
  bool ClutFromTarget(ImageId target, const ClutTargetLoad &load, std::string &error) override;
  bool PaletteRowFromGpuClut(ImageId palettes, std::uint32_t row, std::uint32_t psm, const GpuPalette &palette, std::string &error) override;
  bool WriteClut(std::uint32_t first, std::uint32_t count, const std::uint16_t *halfwords, std::string &error) override;
  bool ReadClut(std::uint16_t halfwords[512], std::string &error) override;
  bool MaterializeTarget(ImageId id, std::uint32_t psm, std::uint32_t tbp, std::uint32_t tbw, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, bool fullWord, std::string &error) override;
  bool Patch(ImageId id, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, const std::vector<std::uint32_t> &words, std::uint32_t mask, std::string &error) override;
  bool PatchFromGlm(ImageId id, std::uint32_t bp, std::uint32_t bw, std::uint32_t psm, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, std::uint32_t mask, std::string &error) override;
  bool Reduce(ImageId id, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, std::vector<std::uint32_t> &words, std::string &error) override;
  bool ReduceMany(const std::vector<ReduceRequest> &requests, std::vector<std::vector<std::uint32_t>> &words, std::string &error) override;
  bool ReduceLater(ImageId id, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, std::uint32_t &ticket, std::string &error) override;
  bool StoreLater(ImageId id, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, std::string &error) override;
  bool TakeStore(std::vector<std::uint32_t> &words, std::string &error) override;
  bool TakeReduced(std::uint32_t ticket, std::vector<std::uint32_t> &words, std::string &error) override;
  bool Tone(ImageId id, std::uint32_t nativeWidth, std::uint32_t nativeHeight, const std::uint32_t palette[256], std::string &error) override;
  bool Compose(const std::uint32_t words[28], ImageId sourceA, ImageId sourceB, std::uint32_t outWidth, std::uint32_t outHeight, std::string &error) override;
  std::uint64_t DisplayImage() const override;
  bool Deinterlace(const gpu::GpuDrawer::DeinterlaceStep &step, std::string &error) override;
  bool Fxaa(std::uint32_t width, std::uint32_t height, std::string &error) override;
  bool PresentScale(bool fromFxaa, std::uint32_t width, std::uint32_t height, std::uint32_t outWidth, std::uint32_t outHeight, float sharpness, std::uint32_t picture, std::string &error) override;
  std::uint64_t PresentImage() const override;
  std::uint64_t FxaaImage() const override;
  bool ReadDisplay(std::uint32_t width, std::uint32_t height, std::vector<std::uint32_t> &pixels, std::string &error, bool presentScaled, bool fxaa = false) override;
  bool ReadImage(ImageId id, std::uint32_t width, std::uint32_t height, std::vector<std::uint32_t> &words, std::string &error) override;
  bool Submit(bool wait, std::string &error) override;
  std::uint32_t SubmitEvery() const override;
  std::uint32_t SubmitAfterWait() const override;
  const Core2GpuStats &Stats() const override;
  std::string BarrierReport() const override;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace coregs::core2

#pragma once

// A second GS backend (a hardware renderer, a recorder) that receives the guest's GS traffic in
// guest order. The runtime keeps every guest-visible GS behaviour (CSR, SIGNAL/FINISH/LABEL,
// interrupts, transfer state); the observer only draws. It runs on the thread that renders the
// GIF stream. Without the render queue that is the emulation thread. With it (start_render_thread),
// every call reaches the observer on the render thread, in guest order: GIF data, privileged
// writes, SetGsCrt and VBlanks go through the queue, and LOCAL->HOST transfers wait for it (never
// served from the download cache), so the guest sees the same values either way.

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ps2::gs {

struct Observer {
    virtual ~Observer() = default;
    // Raw GIF bytes of one path (1, 2 or 3), whole qwords, exactly as the GS receives them.
    virtual void gif(int path, const std::uint8_t *data, std::size_t bytes) = 0;
    // A privileged register write, 0x12000000-0x12001FFF, as the guest made it.
    virtual void privileged(std::uint32_t address, std::uint64_t value) = 0;
    // The kernel's SetGsCrt (the BIOS programs SMODE1/SMODE2/SYNC* from it; the guest never does).
    virtual void set_crt(std::uint32_t interlace, std::uint32_t mode, std::uint32_t field) = 0;
    // Start of a VBlank, after CSR.FIELD changed; odd_field is the field now being displayed.
    virtual void vblank(bool odd_field) = 0;
    // Drops what is left of a GIF packet under way: a rollback starts the stream again at an earlier frame.
    virtual void reset_paths() {}
    // The answer to a LOCAL->HOST transfer when the observer replaces the rasteriser; return false
    // to keep the runtime's own answer.
    virtual bool read_image(std::uint8_t *data, std::uint32_t qwords) { (void)data, (void)qwords; return false; }
    // Saved states: what the observer needs to go on from here, and back. Nothing: it starts from an empty GS.
    virtual void save(std::vector<std::uint8_t> &out) { (void)out; }
    virtual void load(const std::vector<std::uint8_t> &data) { (void)data; }
};

// replace_raster: the software rasteriser stops drawing (the observer is the renderer and answers
// LOCAL->HOST transfers). nullptr removes the observer and restores the rasteriser.
void set_observer(Observer *observer, bool replace_raster);
Observer *observer();
// The guest frame (frame_count()) of the VBlank being delivered to the observer: on the render
// thread frame_count() has already moved on.
std::uint64_t observed_frame();
// SetGsCrt for the observer, in guest order (through the render queue when it runs).
void notify_set_crt(std::uint32_t interlace, std::uint32_t mode, std::uint32_t field);

}

#pragma once
// CSoundCodec and CStreamedWAV, the parts no engine code calls. the port decodes through
// audio/pcm and streams through MusicStream, so neither object exists there; these hold the
// fields the dead functions touch. N and W the same code. unreachable in RiKN/RiKwA: no reference
// but the export table
#include <cstdint>
#include <memory>
#include <vector>

namespace bloomoo::engine {

struct SoundCodec {
    // CSoundCodec::getBufferIfc N 0x10015070 / W 0x10015100: +4
    const std::vector<uint8_t>* getBufferIfc() const { return buffer.get(); }
    // CSoundCodec::flush N 0x10002af4: +4 deleted (vt 0 (1)) and nulled
    void flush() { buffer.reset(); }
    std::unique_ptr<std::vector<uint8_t>> buffer;  // +4
};

// the COM interface at CStreamedWAV +0x28 (vt 8 Release); the port never makes one
struct ComObject {
    virtual ~ComObject() = default;
    virtual void release() = 0;
};

struct StreamedWav {
    // CStreamedWAV::GetBufferSize N 0x100a6de0 / W 0x100a75a0: +0x34
    uint32_t getBufferSize() const { return bufferSize; }
    // CStreamedWAV::Flush N 0x100ef140 / W 0x100ef1c0: the byte +0x3c clear and +0x10 set: +0x10
    // deleted (vt 0 (1)) and nulled; +0x28 set: its Release (vt 8), nulled
    void flush() {
        if (!keepFile && file) file.reset();
        if (com) {
            com->release();
            com = nullptr;
        }
    }
    std::unique_ptr<std::vector<uint8_t>> file;  // +0x10, the CFile
    ComObject* com = nullptr;                     // +0x28
    uint32_t bufferSize = 0;                      // +0x34
    bool keepFile = false;                        // +0x3c
};

}

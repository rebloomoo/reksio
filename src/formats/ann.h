#pragma once
// ann (NVP) animation files, layout from CAnimo::Load3 / CFrame::LoadHeaderNew2
#include "formats/image.h"

#include <optional>
#include <string>
#include <vector>

namespace bloomoo::formats {

// per frame entry inside an event (0x1e byte record)
struct AnnFrameRef {
    uint32_t namePtr = 0;   // nonzero in file -> u32 len + name follows
    uint32_t extraPtr = 0;  // nonzero -> u32 (dropped) + 12 bytes follow
    int16_t dx = 0, dy = 0;
    uint32_t unk0c = 0;
    uint32_t soundPtr = 0;  // nonzero -> u32 len + sound name follows
    uint32_t unk14 = 0;
    uint8_t opacity = 0xff;
    uint8_t unk19 = 0;
    uint32_t unk1a = 0;
    std::string name;
    std::string sound;
    std::vector<uint8_t> extra;  // the 4 dropped bytes, then the 12 kept ones
};

// event record (0x43 bytes)
struct AnnEvent {
    std::string name;
    std::vector<uint8_t> raw;        // full record, fields decoded below
    // runtime CAnimo event record keeps the file layout, +0x22 becomes the index pointer
    uint16_t loopStart() const;      // +0x26
    uint16_t loopEnd() const;        // +0x28, 0 = no loop
    uint16_t loopCount() const;      // +0x2a, 0 = forever
    uint32_t flags() const;          // +0x32: 0x100 hide on stop, 0x20000 ping-pong,
                                     // 0x40000 not interruptible, 0x80000, 0x100000 loop while sound plays
    uint8_t opacity() const;         // +0x36
    std::vector<int> imageIndex;     // per frame -> image
    std::vector<AnnFrameRef> frames;
    // the old layouts (CAnimo::Load(CFile*) N 0x100abe30, LoadNew N 0x100ac4f0) can leave the
    // frame-ref table (+0x1e0) short: refsPastBlock, this event's slot lies past +0x1e0's block
    // or was never written (new[] left it), so every ref of it is heap garbage; refsShort, the
    // slot holds an array of frames.size() refs while imageIndex has more (the old layout's POS
    // array sized by its SEQ chunk). the dll reads such a ref through a garbage pointer
    bool refsPastBlock = false;
    bool refsShort = false;
    // a ref index the dll would read through garbage
    bool refGarbage(int i) const {
        return i >= 0 && i < (int)imageIndex.size() && (refsPastBlock || (refsShort && i >= (int)frames.size()));
    }
};

struct AnnImage {
    int w = 0, h = 0, x = 0, y = 0;
    int compression = 0;
    uint32_t dataSize = 0;           // +0xa -> CFrame +0xb8/+0xbc/+0xc0
    int16_t extraCount = 0;          // +0xe -> +0x90
    uint32_t extra[9] = {};          // +0x10.. -> +0x94.., [3] is the alpha size (+0xa0)
    std::string name;                // NVP: bytes +0x20.. (extra[4..8]), the dll keeps no name
    PackedPixels packed;
    // assetpack's webp copy (formats/webpframes.h, BWA3) of a frame kept rle packed: how its alpha stream comes
    // back from the decoded alpha (annRleAlpha). none: rleCompress8(alpha, w * h, true, -1); past: the same with
    // `past` as the byte past the buffer; bytes: the stream itself
    enum class RleNote : uint8_t { None = 0, Past = 1, Bytes = 2 };
    RleNote rleNote = RleNote::None;
    uint8_t rlePast = 0;
    std::vector<uint8_t> rleBytes;
};

// which loader CAnimo::Load(CFile*) N 0x100abe30 / W 0x100ac600 sends the file to
enum class AnnLayout { Nvp, Pak, Old };

struct AnnFile {
    std::string magic;
    AnnLayout layout = AnnLayout::Nvp;
    // the animo's +0xc4 after a PAK or old-layout load: PIK and PAK keep the one before (the
    // `priorCompression` given to loadAnn), PI2 sets 1, PI3 2. Load3 sets frames[0]'s (NVP)
    int animoCompression = 0;
    // PIK and PAK: the result depends on that prior +0xc4 (CAnimo::Convert skips the frames
    // when it is set, PIK's frames take it as their compression)
    bool usesPriorCompression = false;
    int bpp = 16;
    std::vector<uint8_t> header;  // 0x2c bytes
    uint32_t headerFlags = 0;     // +0x1b, low byte transparency, CAnimo+0x224 keeps & 0xffff00
    uint32_t fps = 0;             // +0x17, CAnimo+0x244 before the script FPS property
    uint8_t opacity = 0xff;       // +0x1f -> CAnimo+0xf8
    uint16_t word248 = 0;         // +0x20 -> CAnimo+0x248
    uint8_t transparency() const { return (uint8_t)(headerFlags & 0xff); }
    // CAnimo+0x224 after Load3: & 0xffff00, | 0x200000 when the 4 magic bytes are NV+ or NVP
    uint32_t animoFlags() const;
    std::string author, description;
    // the load wrote the animo's +0x1f0 / +0x200 (Load3, LoadNew, ReadChunk's EXT chunk); an old
    // layout without that chunk leaves the animo's own
    bool hasText = false;
    std::vector<AnnEvent> events;
    std::vector<AnnImage> images;
    size_t consumed = 0;
    size_t pixelStart = 0;  // where the frames' pixel data starts (after the last frame header)
};

// CAnimo::Load(CFile*) 0x10001cda -> Load3 0x1000447b (NVI / NV+ / NVP), LoadNew (PAK) or the
// old layout (PIK / PI2 / PI3 and any other magic). `priorCompression` is the animo's +0xc4
// before the load, which PIK and PAK keep
std::optional<AnnFile> loadAnn(const std::string& data, int priorCompression = 0);

// a CFrame as the save functions read it (CGraphicsObject fields). unreachable in RiKN/RiKwA:
// nothing calls CAnimo::Save / Save3 but the vtable (no ANIMO method saves)
struct AnnSaveFrame {
    int w = 0, h = 0, x = 0, y = 0;  // +0x38, +0x3c, +0x7c, +0x80
    int bpp = 16;                    // +0x48 (vt 0x84, the pixel size)
    int compression = 0;             // +0xc4
    std::vector<uint8_t> data;       // +0x44
    uint32_t sizeB8 = 0, sizeBC = 0, sizeC0 = 0;
    bool hasAlpha = false;           // +0xb0 set
    std::vector<uint8_t> alpha;      // +0xb0
    int32_t count90 = 0;             // +0x90, the dwords at +0x94.. ([3] is +0xa0, the alpha size)
    uint32_t m94[9] = {};
    int32_t alphaSize() const { return (int32_t)m94[3]; }
    // the CFrame members the editing functions read (annedit.h): +0x158 the compression SaveHeader
    // keeps, +0x15c / +0x160 the position offset, +0x164 / +0x168 the frame position (GetPosition,
    // vt 0xd8), the clip +0x58..+0x64
    int32_t compression158 = 0;
    int32_t offX = 0, offY = 0;
    int32_t posX = 0, posY = 0;
    int32_t clipX0 = 0, clipY0 = 0, clipX1 = 0, clipY1 = 0;
    // risp (annSaveHeaderName): the frame's CXObject name (+8), null until setName (CFrame::LoadHeaderNew2 0x10003ee0
    // from the header's 0x20, CAnimo::AddFrame 0x10006550 from the source's file name); the object's file name
    // (+0x18, CGraphicsObject::getFileName 0x10002590) that AddFrame takes from its source
    std::optional<std::string> name;
    std::string fileName;
};

// a CAnimo as Save3 reads it
struct AnnSaveAnimo {
    int bpp = 16;                    // +0x48
    uint32_t fps = 0;                // +0x244
    uint32_t flags = 0;              // +0x224
    uint32_t transparency = 0;       // +0x4c
    uint8_t opacity = 0xff;          // +0xf8
    uint16_t word248 = 0;            // +0x248
    std::string author, description; // +0x1f0, +0x200
    std::vector<AnnEvent> events;    // +0x1dc (raw records) and +0x1e0 (refs)
    std::vector<AnnSaveFrame> frames;  // +0x228
    // for the editing functions (annedit.h): +0x1e4, a CSound pointer per event and frame (0 none,
    // any other value stands for the object); +0x254 the current one; +0x220 the current event;
    // the sounds the functions deleted (vt 0 with 1), in order
    std::vector<std::vector<uintptr_t>> sounds;
    uintptr_t currentSound = 0;
    int32_t currentEvent = 0;
    std::vector<uintptr_t> deletedSounds;
};

// CGraphicsObject::Compress(compression) N 0x100bad50 / W 0x100baed0
void frameCompress(AnnSaveFrame& f, int compression);
// CFrame::SaveHeaderNew(CFile*, compression) N 0x100a79d0 / W 0x100a8190: 0x34 bytes
std::string frameSaveHeaderNew(AnnSaveFrame& f, int compression);
// CFrame::Save(CFile*, compression) N 0x100a7c90 / W 0x100a8450
std::string frameSave(const AnnSaveFrame& f, int compression);
// CAnimo::Save(CFile*, compression) N 0x100a85d0 / W 0x100a8da0: the 0xc byte old header only
std::string animoSaveOld(int images, int bpp, int compression);
// CAnimo::Save3(CFile*, compression) N 0x100aa9b0 / W 0x100ab180: the NVP file
std::string animoSave3(AnnSaveAnimo& a, int compression);
// CAnimo::Save(CXString, compression) N 0x100acd30 / W 0x100ad500: CFile::Open(name, 0x16),
// Save3 when it opened, Close. false when the open failed
bool animoSaveFile(const std::string& path, AnnSaveAnimo& a, int compression);

// CGraphicsObject::GetRealBpp N 0x100ba9b0 / W 0x100baa70: the depth for a flag
int realBpp(int flags);
// CGraphicsObject::GetFlagBpp N 0x100baa30 / W 0x100baaf0: the flag for a depth
int flagBpp(int bpp);

// the alpha stream of a frame the dll keeps rle packed (compression 4, or 3 once its lzo is undone: CFrame +0xd4 /
// riu +0xb4 4 after the load) as the frame's own alpha pointer holds it (risp +0xbc, riu +0x9c): the file's bytes,
// or for a webp copy the decoded alpha coded again as the file's note says. empty for any other frame and for one
// without alpha. `decoded` is the frame's decodePixels
bool annKeepsRle(const AnnImage& im);
std::vector<uint8_t> annRleAlpha(const AnnImage& im, const Bitmap& decoded);
// what a webp copy needs to give annRleAlpha of the original frame again: None when the coder gives it as it is
AnnImage::RleNote annRleNoteFor(const AnnImage& orig, const Bitmap& decoded, uint8_t& past);

// frame i's pixels. one kept against an earlier frame (webpBase) decodes that one first, and
// its base, and so on: nothing is kept between calls
Bitmap decodeAnnImage(const AnnFile& a, size_t i);
// all frames in order, each base decoded once
std::vector<Bitmap> decodeAnnImages(const AnnFile& a);

}

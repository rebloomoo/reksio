#include "formats/jpeg.h"

#include "objects/behaviour.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <memory>

// the JPEG decoder statically linked into bloomoo.dll, ported from its decompile (N addresses,
// has the function list). the names here say what
// the code does. the decompressor object's fields are members of Dec, its sub-objects (the
// controllers, the entropy decoder, the upsampler, ...) are members too, their methods are
// chosen by the same tests as the dll's start_pass code. what the dll only reaches through
// parameters it never changes from the defaults (the fast and float IDCTs, the reduced size
// IDCTs, colour quantization, the merged upsampler, raw data and buffered image output) is
// listed in the coverage doc and not ported: no input reaches it.
//
// error_exit (N 0x10132f60) prints the message and calls jpeg_destroy, then returns into the
// code that raised it, which goes on with the memory manager gone: in the dll that ends in a
// crash. here it throws and the decode stops with what it has; the caller guards it.

namespace bloomoo::formats {

namespace {

struct JpegError {
    int code;
};

// jpeg_natural_order N 0x101a97e0: zigzag to natural, 16 extra 63s
const int kNatural[80] = {0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,  12, 19, 26, 33,
                          40, 48, 41, 34, 27, 20, 13, 6,  7,  14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36,
                          29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54,
                          47, 55, 62, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63, 63};
// extend_test / extend_offset N 0x101a9920 / 0x101a9960 (the progressive decoder's copies at
// 0x101a99a0 / 0x101a99e0 hold the same values)
const int kExtendTest[16] = {0, 1, 2, 4, 8, 16, 32, 64, 128, 256, 512, 1024, 2048, 4096, 8192, 16384};
const int kExtendOffset[16] = {0,     -1,    -3,    -7,     -15,    -31,    -63,    -127,
                               -255,  -511,  -1023, -2047,  -4095,  -8191,  -16383, -32767};

inline int extend(int x, int s) { return x < kExtendTest[s] ? x + kExtendOffset[s] : x; }

// jdiv_round_up 0x10136a40 / jround_up 0x10136a50: signed division
inline int divRoundUp(int a, int b) { return (a + b - 1) / b; }
inline int roundUp(int a, int b) {
    int c = a + b - 1;
    return c - c % b;
}

using Sample = uint8_t;
using Row = Sample*;

struct QTable {
    uint16_t q[64] = {};
};
struct HTable {
    uint8_t bits[17] = {};
    uint8_t huffval[256] = {};
};
// the derived table of jpeg_make_d_derived_tbl N 0x10138230 (0x590 bytes)
struct DTable {
    int maxcode[18] = {};
    int valoffset[17] = {};
    const HTable* pub = nullptr;
    int lookNbits[256] = {};
    uint8_t lookSym[256] = {};
};

struct Comp {
    int id = 0, index = 0, h = 0, v = 0, tq = 0, dcTbl = 0, acTbl = 0;
    int widthInBlocks = 0, heightInBlocks = 0, dctScaled = 8;
    int dsWidth = 0, dsHeight = 0;
    bool needed = true;
    int mcuWidth = 0, mcuHeight = 0, mcuBlocks = 0, mcuSampleWidth = 0, lastColWidth = 0, lastRowHeight = 0;
    QTable* quant = nullptr;  // the latched copy (+0x4c)
};

// a JSAMPARRAY owner: rows of `width` samples
struct Rows {
    std::vector<std::vector<Sample>> store;
    std::vector<Row> rows;
    void alloc(size_t w, size_t n) {
        store.assign(n, std::vector<Sample>(w, 0));
        rows.resize(n);
        for (size_t i = 0; i < n; i++) rows[i] = store[i].data();
    }
};

struct Block {
    int16_t v[64];
};

struct Dec {
    // the source manager (stdio, 0x1000 byte reads) over the bytes
    const std::string* file = nullptr;
    size_t filePos = 0;
    std::vector<uint8_t> inBuf = std::vector<uint8_t>(0x1000);
    const uint8_t* next = nullptr;
    size_t avail = 0;
    bool startOfFile = true;
    int numWarnings = 0;

    // the header
    int imageWidth = 0, imageHeight = 0, numComponents = 0, jpegColorSpace = 0, outColorSpace = 0;
    int outputWidth = 0, outputHeight = 0, outColorComponents = 0, outputComponents = 0, recOutbufHeight = 1;
    int outputScanline = 0;
    int inputScanNumber = 0, inputIMCURow = 0, outputScanNumber = 0, outputIMCURow = 0;
    QTable* quant[4] = {};
    HTable* dcHuff[4] = {};
    HTable* acHuff[4] = {};
    std::vector<std::unique_ptr<QTable>> qStore;
    std::vector<std::unique_ptr<HTable>> hStore;
    int dataPrecision = 0;
    std::vector<Comp> comps;
    bool progressive = false, arith = false;
    int restartInterval = 0;
    bool sawJFIF = false, sawAdobe = false;
    uint8_t adobeTransform = 0;
    uint8_t jfifMajor = 1, jfifMinor = 1, densityUnit = 0;
    uint16_t xDensity = 1, yDensity = 1;
    bool ccir601 = false;
    int maxH = 1, maxV = 1, minDCTScaled = 8, totalIMCURows = 0;
    int compsInScan = 0;
    Comp* curComp[4] = {};
    int mcusPerRow = 0, mcuRowsInScan = 0, blocksInMCU = 0;
    int mcuMembership[10] = {};
    int Ss = 0, Se = 0, Ah = 0, Al = 0;
    int unreadMarker = 0;
    int globalState = 0;
    // (coef_bits) progressive history, -1 = none yet
    std::vector<std::array<int, 64>> coefBits;
    bool hasCoefBits = false;
    std::vector<Sample> rangeTable;
    Sample* rangeLimit = nullptr;  // sample_range_limit (+0x120)

    // the marker reader (+0x194)
    bool sawSOI = false, sawSOF = false;
    int nextRestartNum = 0, discardedBytes = 0;
    // the input controller (+0x190)
    bool hasMultipleScans = false, eoiReached = false, inheaders = true;
    enum class Consume { Markers, Data } consume = Consume::Markers;
    // the master (+0x180)
    bool isDummyPass = false, usingMerged = false;
    int passNumber = 0;

    // DCT controller (+0x19c): the per component multiplier tables
    std::vector<std::array<int, 64>> dctMult;
    std::vector<int> curMethod;

    // entropy decoder (+0x198)
    uint32_t getBuffer = 0;
    int bitsLeft = 0;
    bool insufficientData = false;
    int lastDC[4] = {};
    int restartsToGo = 0;
    unsigned EOBRUN = 0;
    DTable dcDerived[4], acDerived[4];
    bool dcDerivedSet[4] = {}, acDerivedSet[4] = {};
    DTable* dcCur[10] = {};
    DTable* acCur[10] = {};
    bool dcNeeded[10] = {}, acNeeded[10] = {};
    DTable* acDerivedTbl = nullptr;  // progressive AC (+0x3c)
    enum class Mcu { Huff, DCFirst, ACFirst, DCRefine, ACRefine } mcu = Mcu::Huff;

    // the coefficient controller (+0x188)
    int mcuCtr = 0, mcuVertOffset = 0, mcuRowsPerIMCU = 0;
    Block* mcuBuffer[10] = {};
    std::vector<Block> mcuStore;
    std::vector<std::vector<Block>> wholeImage;  // per component, heightInBlocks rounded x widthInBlocks rounded
    std::vector<int> wholeWidth;
    std::vector<std::array<int, 6>> coefBitsLatch;
    enum class Out { OnePass, Data, Smooth } coefOut = Out::OnePass;

    // the main controller (+0x184)
    std::vector<Rows> mainBuf;           // per component
    std::vector<std::vector<Row>> xbuf[2];  // the funny pointer lists, with their offsets
    std::vector<size_t> xbufBase;
    bool bufferFull = false;
    unsigned rowgroupCtr = 0, rowgroupsAvail = 0;
    int whichFunny = 0, contextState = 0, iMCURowCtr = 0;
    bool contextRows = false;

    // the upsampler (+0x1a0)
    std::vector<Rows> colorBuf;
    std::vector<int> upMethod;  // 0 noop, 1 fullsize, 2 int, 3 h2v1, 4 h2v2, 5 h2v1 fancy, 6 h2v2 fancy
    std::vector<int> rowgroupHeight;
    std::vector<uint8_t> hExpand, vExpand;
    std::vector<Row> colorRow[10];  // the per component row pointer for fullsize (input rows)
    int nextRowOut = 0;
    unsigned rowsToGo = 0;
    bool needContextRows = false;

    // the colour deconverter (+0x1a4)
    int ccMethod = 0;  // 0 null, 1 grayscale, 2 ycc rgb, 3 gray rgb, 4 ycck cmyk
    std::vector<int> CrR, CbB, CrG, CbG;

    // ---- the source manager: fill_input_buffer N 0x10132e20, skip_input_data 0x10132ea0 ----
    void fill() {
        size_t n = std::min<size_t>(0x1000, file->size() - std::min(filePos, file->size()));
        if (n) std::memcpy(inBuf.data(), file->data() + filePos, n);
        filePos += n;
        if (n == 0) {
            if (startOfFile) errexit(0x2a);
            warn(0x78);
            inBuf[0] = 0xff;
            inBuf[1] = 0xd9;
            n = 2;
        }
        avail = n;
        next = inBuf.data();
        startOfFile = false;
    }
    void skip(long n) {
        if (n > 0) {
            while (n > (long)avail) {
                n -= (long)avail;
                fill();
            }
            next += n;
            avail -= (size_t)n;
        }
    }
    int byte() {
        if (avail == 0) fill();
        avail--;
        return *next++;
    }
    int u16() {
        int a = byte();
        return (a << 8) + byte();
    }

    [[noreturn]] void errexit(int code) { throw JpegError{code}; }
    // emit_message -1 (N 0x10132fe0): only the count; the message goes to stderr in the dll
    void warn(int) { numWarnings++; }

    // ---- the marker reader ----
    // get_soi N 0x10133ec0
    void getSOI() {
        if (sawSOI) errexit(0x3d);
        restartInterval = 0;
        jpegColorSpace = 0;
        ccir601 = false;
        sawJFIF = false;
        jfifMajor = 1;
        jfifMinor = 1;
        densityUnit = 0;
        xDensity = 1;
        yDensity = 1;
        sawAdobe = false;
        adobeTransform = 0;
        sawSOI = true;
    }
    // get_sof N 0x10133f70
    void getSOF(bool isProg, bool isArith) {
        progressive = isProg;
        arith = isArith;
        int length = u16();
        dataPrecision = byte();
        imageHeight = u16();
        imageWidth = u16();
        numComponents = byte();
        if (sawSOF) errexit(0x3a);
        if (imageHeight == 0 || imageWidth == 0 || numComponents < 1) errexit(0x20);
        if (length - 8 != numComponents * 3) errexit(0xb);
        if (comps.empty()) comps.resize((size_t)numComponents);
        for (int ci = 0; ci < numComponents; ci++) {
            Comp& c = comps[(size_t)ci];
            c.index = ci;
            c.id = byte();
            int hv = byte();
            c.h = hv >> 4;
            c.v = hv & 0xf;
            c.tq = byte();
        }
        sawSOF = true;
    }
    // get_sos N 0x101342a0
    void getSOS() {
        if (!sawSOF) errexit(0x3e);
        int length = u16();
        int n = byte();
        if (length != n * 2 + 6 || n < 1 || n > 4) errexit(0xb);
        compsInScan = n;
        for (int i = 0; i < n; i++) {
            int cc = byte();
            int c = byte();
            int ci = 0;
            for (; ci < numComponents; ci++)
                if (cc == comps[(size_t)ci].id) break;
            if (ci == numComponents) errexit(5);
            Comp& comp = comps[(size_t)ci];
            curComp[i] = &comp;
            comp.dcTbl = c >> 4;
            comp.acTbl = c & 0xf;
        }
        Ss = byte();
        Se = byte();
        int a = byte();
        Ah = a >> 4;
        Al = a & 0xf;
        nextRestartNum = 0;
        inputScanNumber++;
    }
    // get_dht N 0x101345c0
    void getDHT() {
        int length = u16() - 2;
        while (length > 16) {
            int index = byte();
            uint8_t bits[17] = {};
            int count = 0;
            for (int i = 1; i <= 16; i++) {
                bits[i] = (uint8_t)byte();
                count += bits[i];
            }
            length -= 17;
            if (count > 256 || count > length) errexit(8);
            uint8_t huffval[256] = {};
            for (int i = 0; i < count; i++) huffval[i] = (uint8_t)byte();
            length -= count;
            HTable** slot;
            if (index & 0x10) {
                index -= 0x10;
                if (index < 0 || index > 3) errexit(0x1e);
                slot = &acHuff[index];
            } else {
                if (index < 0 || index > 3) errexit(0x1e);
                slot = &dcHuff[index];
            }
            if (!*slot) {
                hStore.push_back(std::make_unique<HTable>());
                *slot = hStore.back().get();
            }
            std::memcpy((*slot)->bits, bits, sizeof bits);
            std::memcpy((*slot)->huffval, huffval, sizeof huffval);
        }
        if (length != 0) errexit(0xb);
    }
    // get_dqt N 0x101348f0
    void getDQT() {
        int length = u16() - 2;
        while (length > 0) {
            int n = byte();
            int prec = n >> 4;
            n &= 0xf;
            if (n > 3) errexit(0x1f);
            if (!quant[n]) {
                qStore.push_back(std::make_unique<QTable>());
                quant[n] = qStore.back().get();
            }
            QTable* q = quant[n];
            for (int i = 0; i < 64; i++) {
                int t = prec ? u16() : byte();
                q->q[kNatural[i]] = (uint16_t)t;
            }
            length -= prec ? 129 : 65;
        }
        if (length != 0) errexit(0xb);
    }
    // get_dri N 0x10134b70
    void getDRI() {
        if (u16() != 4) errexit(0xb);
        restartInterval = u16();
    }
    // get_interesting_appn N 0x10134f80 with examine_app0 0x10134c70 / examine_app14 0x10134ed0
    void getAPPn(int marker) {
        int length = u16() - 2;
        int numbytes = length >= 14 ? 14 : (length > 0 ? length : 0);
        uint8_t b[14] = {};
        for (int i = 0; i < numbytes; i++) b[i] = (uint8_t)byte();
        int remaining = length - numbytes;
        if (marker == 0xe0) {
            int datalen = numbytes;
            if (datalen >= 14 && b[0] == 'J' && b[1] == 'F' && b[2] == 'I' && b[3] == 'F' && b[4] == 0) {
                sawJFIF = true;
                jfifMajor = b[5];
                jfifMinor = b[6];
                densityUnit = b[7];
                xDensity = (uint16_t)(b[8] * 256 + b[9]);
                yDensity = (uint16_t)(b[10] * 256 + b[11]);
                if (jfifMajor != 1) warn(0x77);
                (void)remaining;
            }
        } else if (marker == 0xee) {
            if (numbytes >= 12 && b[0] == 'A' && b[1] == 'd' && b[2] == 'o' && b[3] == 'b' && b[4] == 'e') {
                adobeTransform = b[11];
                sawAdobe = true;
            }
        } else {
            errexit(0x44);
        }
        if (remaining > 0) skip(remaining);
    }
    // skip_variable N 0x10135390
    void skipVariable() {
        int length = u16() - 2;
        if (length > 0) skip(length);
    }
    // first_marker N 0x10135570
    void firstMarker() {
        int c = byte();
        int c2 = byte();
        if (c != 0xff || c2 != 0xd8) errexit(0x35);
        unreadMarker = c2;
    }
    // next_marker N 0x10135440
    void nextMarker() {
        int c;
        for (;;) {
            c = byte();
            while (c != 0xff) {
                discardedBytes++;
                c = byte();
            }
            do c = byte();
            while (c == 0xff);
            if (c != 0) break;
            discardedBytes += 2;
        }
        if (discardedBytes != 0) {
            warn(0x74);
            discardedBytes = 0;
        }
        unreadMarker = c;
    }
    // read_markers N 0x10135620 (its jump table at 0x10135860 / 0x101358a0): 1 = SOS, 2 = EOI
    int readMarkers() {
        for (;;) {
            if (unreadMarker == 0) {
                if (!sawSOI) firstMarker();
                else nextMarker();
            }
            int m = unreadMarker;
            if (m == 0xd8) getSOI();
            else if (m == 0xc0 || m == 0xc1) getSOF(false, false);
            else if (m == 0xc2) getSOF(true, false);
            else if (m == 0xc9) getSOF(false, true);
            else if (m == 0xca) getSOF(true, true);
            else if ((m >= 0xc3 && m <= 0xcf && m != 0xc4 && m != 0xc9 && m != 0xca && m != 0xcc)) errexit(0x3c);
            else if (m == 0xda) {
                getSOS();
                unreadMarker = 0;
                return 1;
            } else if (m == 0xd9) {
                unreadMarker = 0;
                return 2;
            } else if (m == 0xcc || m == 0xdc) skipVariable();  // DAC, DNL
            else if (m == 0xc4) getDHT();
            else if (m == 0xdb) getDQT();
            else if (m == 0xdd) getDRI();
            else if (m == 0xe0 || m == 0xee) getAPPn(m);
            else if (m >= 0xe1 && m <= 0xef) skipVariable();
            else if (m == 0xfe) skipVariable();
            else if (m == 0x01 || (m >= 0xd0 && m <= 0xd7)) {
                // RST / TEM: a trace message only
            } else
                errexit(0x44);
            unreadMarker = 0;
        }
    }
    // jpeg_resync_to_restart N 0x10135a30
    void resync(int desired) {
        int marker = unreadMarker;
        warn(0x79);
        for (;;) {
            int action;
            if (marker < 0xc0) action = 2;
            else if (marker < 0xd0 || marker > 0xd7) action = 3;
            else if (marker == 0xd0 + ((desired + 1) & 7) || marker == 0xd0 + ((desired + 2) & 7)) action = 3;
            else if (marker == 0xd0 + ((desired - 1) & 7) || marker == 0xd0 + ((desired - 2) & 7)) action = 2;
            else action = 1;
            if (action == 1) {
                unreadMarker = 0;
                return;
            }
            if (action == 3) return;
            nextMarker();
            marker = unreadMarker;
        }
    }
    // read_restart_marker N 0x101359a0
    void readRestartMarker() {
        if (unreadMarker == 0) nextMarker();
        if (unreadMarker == 0xd0 + nextRestartNum) unreadMarker = 0;
        else resync(nextRestartNum);
        nextRestartNum = (nextRestartNum + 1) & 7;
    }

    // ---- the input controller ----
    // initial_setup N 0x101338b0
    void initialSetup() {
        if (imageHeight > 0xffdc || imageWidth > 0xffdc) errexit(0x29);
        if (dataPrecision != 8) errexit(0xf);
        if (numComponents > 10) errexit(0x1a);
        maxH = maxV = 1;
        for (Comp& c : comps) {
            if (c.h < 1 || c.h > 4 || c.v < 1 || c.v > 4) errexit(0x12);
            maxH = std::max(maxH, c.h);
            maxV = std::max(maxV, c.v);
        }
        minDCTScaled = 8;
        for (Comp& c : comps) {
            c.dctScaled = 8;
            c.widthInBlocks = divRoundUp(c.h * imageWidth, maxH * 8);
            c.heightInBlocks = divRoundUp(c.v * imageHeight, maxV * 8);
            c.dsWidth = divRoundUp(c.h * imageWidth, maxH);
            c.dsHeight = divRoundUp(c.v * imageHeight, maxV);
            c.needed = true;
            c.quant = nullptr;
        }
        totalIMCURows = divRoundUp(imageHeight, maxV * 8);
        hasMultipleScans = !(numComponents <= compsInScan && !progressive);
    }
    // per_scan_setup N 0x10133ab0
    void perScanSetup() {
        if (compsInScan == 1) {
            Comp& c = *curComp[0];
            mcusPerRow = c.widthInBlocks;
            mcuRowsInScan = c.heightInBlocks;
            c.mcuWidth = c.mcuHeight = c.mcuBlocks = 1;
            c.mcuSampleWidth = c.dctScaled;
            c.lastColWidth = 1;
            int t = c.heightInBlocks % c.v;
            c.lastRowHeight = t ? t : c.v;
            blocksInMCU = 1;
            mcuMembership[0] = 0;
            return;
        }
        if (compsInScan < 1 || compsInScan > 4) errexit(0x1a);
        mcusPerRow = divRoundUp(imageWidth, maxH * 8);
        mcuRowsInScan = divRoundUp(imageHeight, maxV * 8);
        blocksInMCU = 0;
        for (int i = 0; i < compsInScan; i++) {
            Comp& c = *curComp[i];
            c.mcuWidth = c.h;
            c.mcuHeight = c.v;
            c.mcuBlocks = c.h * c.v;
            c.mcuSampleWidth = c.h * c.dctScaled;
            int t = (unsigned)c.widthInBlocks % (unsigned)c.h;
            c.lastColWidth = t ? t : c.h;
            t = (unsigned)c.heightInBlocks % (unsigned)c.v;
            c.lastRowHeight = t ? t : c.v;
            if (blocksInMCU + c.mcuBlocks > 10) errexit(0xd);
            for (int k = c.mcuBlocks; k > 0; k--) mcuMembership[blocksInMCU++] = i;
        }
    }
    // latch_quant_tables N 0x10133c60
    void latchQuantTables() {
        for (int i = 0; i < compsInScan; i++) {
            Comp& c = *curComp[i];
            if (c.quant) continue;
            int q = c.tq;
            if (q < 0 || q > 3 || !quant[q]) errexit(0x34);
            qStore.push_back(std::make_unique<QTable>(*quant[q]));
            c.quant = qStore.back().get();
        }
    }
    // start_input_pass N 0x10133d10
    void startInputPass() {
        perScanSetup();
        latchQuantTables();
        entropyStartPass();
        coefStartInputPass();
        consume = Consume::Data;
    }
    // finish_input_pass N 0x10133e50
    void finishInputPass() { consume = Consume::Markers; }
    // consume_markers N 0x10133d50: 1 = SOS, 2 = EOI
    int consumeMarkers() {
        if (eoiReached) return 2;
        int v = readMarkers();
        if (v == 1) {
            if (inheaders) {
                initialSetup();
                inheaders = false;
                return 1;
            }
            if (!hasMultipleScans) errexit(0x23);
            startInputPass();
        } else if (v == 2) {
            eoiReached = true;
            if (inheaders) {
                if (sawSOF) errexit(0x3b);
            } else if (inputScanNumber < outputScanNumber) {
                outputScanNumber = inputScanNumber;
            }
        }
        return v;
    }
    int consumeInput() { return consume == Consume::Markers ? consumeMarkers() : coefConsumeData(); }

    // ---- default_decompress_parms N 0x10132980 ----
    void defaultParms() {
        if (numComponents == 1) {
            jpegColorSpace = outColorSpace = 1;
        } else if (numComponents == 3) {
            if (sawJFIF) {
                jpegColorSpace = 3;
            } else if (sawAdobe) {
                if (adobeTransform == 0) jpegColorSpace = 2;
                else {
                    if (adobeTransform != 1) warn(0x72);
                    jpegColorSpace = 3;
                }
            } else {
                int a = comps[0].id, b = comps[1].id, c = comps[2].id;
                if (a == 1 && b == 2 && c == 3) jpegColorSpace = 3;
                else if (a == 82 && b == 71 && c == 66) jpegColorSpace = 2;
                else {
                    warn(0x6f);
                    jpegColorSpace = 3;
                }
            }
            outColorSpace = 2;
        } else if (numComponents == 4) {
            if (sawAdobe && adobeTransform) {
                if (adobeTransform != 2) warn(0x72);
                jpegColorSpace = 5;
            } else {
                jpegColorSpace = 4;
            }
            outColorSpace = 4;
        } else {
            jpegColorSpace = outColorSpace = 0;
        }
    }

    // ---- the master ----
    // jpeg_calc_output_dimensions N 0x101331c0 with scale 1/1
    void calcOutputDimensions() {
        if (globalState != 0xca) errexit(0x14);
        outputWidth = imageWidth;
        outputHeight = imageHeight;
        minDCTScaled = 8;
        for (Comp& c : comps) c.dctScaled = 8;
        for (Comp& c : comps) {
            c.dsWidth = divRoundUp(c.h * c.dctScaled * imageWidth, maxH * 8);
            c.dsHeight = divRoundUp(c.v * c.dctScaled * imageHeight, maxV * 8);
        }
        switch (outColorSpace) {
        case 1: outColorComponents = 1; break;
        case 2: case 3: outColorComponents = 3; break;
        case 4: case 5: outColorComponents = 4; break;
        default: outColorComponents = numComponents;
        }
        outputComponents = outColorComponents;
        // use_merged_upsample 0x10133140 is false with fancy upsampling on
        recOutbufHeight = 1;
    }
    // prepare_range_limit_table N 0x101333f0
    void prepareRangeLimit() {
        rangeTable.assign(5 * 256 + 128, 0);
        Sample* t = rangeTable.data() + 256;
        rangeLimit = t;
        for (int i = 0; i < 256; i++) t[i] = (Sample)i;
        std::memset(t + 256, 0xff, 0x180);
        std::memset(t + 256 + 0x180, 0, 0x180);
        std::memcpy(t + 256 + 0x300, rangeLimit, 0x80);
    }

    // ---- the entropy decoders ----
    // jpeg_make_d_derived_tbl N 0x10138230
    void makeDerived(bool isDC, int tblno, DTable& d) {
        if (tblno < 0 || tblno > 3) errexit(0x32);
        HTable* h = isDC ? dcHuff[tblno] : acHuff[tblno];
        if (!h) errexit(0x32);
        d = DTable{};
        d.pub = h;
        char huffsize[257];
        unsigned huffcode[257];
        int p = 0;
        for (int l = 1; l <= 16; l++) {
            int i = h->bits[l];
            if (i + p > 256) errexit(8);
            while (i--) huffsize[p++] = (char)l;
        }
        huffsize[p] = 0;
        int numsymbols = p;
        unsigned code = 0;
        int si = huffsize[0];
        p = 0;
        while (huffsize[p]) {
            while ((int)huffsize[p] == si) {
                huffcode[p++] = code;
                code++;
            }
            if ((int)code >= (1 << si)) errexit(8);
            code <<= 1;
            si++;
        }
        p = 0;
        for (int l = 1; l <= 16; l++) {
            if (h->bits[l]) {
                d.valoffset[l] = p - (int)huffcode[p];
                p += h->bits[l];
                d.maxcode[l] = (int)huffcode[p - 1];
            } else {
                d.maxcode[l] = -1;
            }
        }
        d.maxcode[17] = 0xfffff;
        std::memset(d.lookNbits, 0, sizeof d.lookNbits);
        p = 0;
        for (int l = 1; l <= 8; l++) {
            for (int i = 1; i <= (int)h->bits[l]; i++, p++) {
                int lookbits = (int)huffcode[p] << (8 - l);
                for (int ctr = 1 << (8 - l); ctr > 0; ctr--) {
                    d.lookNbits[lookbits] = l;
                    d.lookSym[lookbits] = h->huffval[p];
                    lookbits++;
                }
            }
        }
        if (isDC)
            for (int i = 0; i < numsymbols; i++)
                if (h->huffval[i] > 15) errexit(8);
    }
    // jpeg_fill_bit_buffer N 0x10138520
    bool fillBits(int nbits) {
        if (unreadMarker == 0) {
            while (bitsLeft < 25) {
                int c = byte();
                if (c == 0xff) {
                    do c = byte();
                    while (c == 0xff);
                    if (c != 0) {
                        unreadMarker = c;
                        goto noMore;
                    }
                    c = 0xff;
                }
                getBuffer = (getBuffer << 8) | (uint32_t)c;
                bitsLeft += 8;
            }
            return true;
        }
    noMore:
        if (nbits > bitsLeft) {
            if (!insufficientData) {
                warn(0x75);
                insufficientData = true;
            }
            getBuffer <<= (25 - bitsLeft) & 0x1f;
            bitsLeft = 25;
        }
        return true;
    }
    int getBits(int n) {
        if (bitsLeft < n) fillBits(n);
        bitsLeft -= n;
        return (int)(getBuffer >> (bitsLeft & 0x1f)) & ((1 << n) - 1);
    }
    int getBit() {
        if (bitsLeft < 1) fillBits(1);
        bitsLeft--;
        return (int)(getBuffer >> (bitsLeft & 0x1f)) & 1;
    }
    // jpeg_huff_decode N 0x10138650
    int huffDecodeSlow(const DTable& d, int minBits) {
        int l = minBits;
        if (bitsLeft < l) fillBits(l);
        bitsLeft -= l;
        int code = (int)(getBuffer >> (bitsLeft & 0x1f)) & ((1 << l) - 1);
        while (code > d.maxcode[l]) {
            code <<= 1;
            if (bitsLeft < 1) fillBits(1);
            bitsLeft--;
            code |= (int)(getBuffer >> (bitsLeft & 0x1f)) & 1;
            l++;
        }
        if (l > 16) {
            warn(0x76);
            return 0;
        }
        return d.pub->huffval[code + d.valoffset[l]];
    }
    // HUFF_DECODE: the 8 bit lookahead, else the slow path
    int huffDecode(const DTable& d) {
        int minBits = 1;
        if (bitsLeft < 8) {
            fillBits(0);
            if (bitsLeft < 8) return huffDecodeSlow(d, 1);
        }
        int look = (int)(getBuffer >> ((bitsLeft - 8) & 0x1f)) & 0xff;
        int nb = d.lookNbits[look];
        if (nb) {
            bitsLeft -= nb;
            return d.lookSym[look];
        }
        minBits = 9;
        return huffDecodeSlow(d, minBits);
    }
    // start_pass_huff_decoder N 0x10138be0 / start_pass_phuff_decoder N 0x10139790
    void entropyStartPass() {
        if (progressive) {
            phuffStartPass();
            return;
        }
        if (Ss != 0 || Se != 63 || Ah != 0 || Al != 0) warn(0x7a);
        for (int i = 0; i < compsInScan; i++) {
            Comp& c = *curComp[i];
            makeDerived(true, c.dcTbl, dcDerived[c.dcTbl]);
            dcDerivedSet[c.dcTbl] = true;
            makeDerived(false, c.acTbl, acDerived[c.acTbl]);
            acDerivedSet[c.acTbl] = true;
            lastDC[i] = 0;
        }
        for (int b = 0; b < blocksInMCU; b++) {
            Comp& c = *curComp[mcuMembership[b]];
            dcCur[b] = &dcDerived[c.dcTbl];
            acCur[b] = &acDerived[c.acTbl];
            if (c.needed) {
                dcNeeded[b] = true;
                acNeeded[b] = c.dctScaled > 1;
            } else {
                dcNeeded[b] = acNeeded[b] = false;
            }
        }
        bitsLeft = 0;
        getBuffer = 0;
        insufficientData = false;
        restartsToGo = restartInterval;
        mcu = Mcu::Huff;
    }
    void phuffStartPass() {
        bool isDCBand = Ss == 0;
        bool bad = false;
        if (isDCBand) {
            if (Se != 0) bad = true;
        } else {
            if (Ss > Se || Se > 63) bad = true;
            if (compsInScan != 1) bad = true;
        }
        if (Ah != 0 && Al != Ah - 1) bad = true;
        if (Al > 13 || bad) errexit(0x10);
        for (int i = 0; i < compsInScan; i++) {
            int ci = curComp[i]->index;
            auto& cb = coefBits[(size_t)ci];
            if (!isDCBand && cb[0] < 0) warn(0x73);
            for (int k = Ss; k <= Se; k++) {
                int expected = cb[(size_t)k] < 0 ? 0 : cb[(size_t)k];
                if (Ah != expected) warn(0x73);
                cb[(size_t)k] = Al;
            }
        }
        if (Ah == 0) mcu = isDCBand ? Mcu::DCFirst : Mcu::ACFirst;
        else mcu = isDCBand ? Mcu::DCRefine : Mcu::ACRefine;
        for (int i = 0; i < compsInScan; i++) {
            Comp& c = *curComp[i];
            if (isDCBand) {
                if (Ah == 0) {
                    makeDerived(true, c.dcTbl, dcDerived[c.dcTbl]);
                    dcDerivedSet[c.dcTbl] = true;
                }
            } else {
                makeDerived(false, c.acTbl, acDerived[c.acTbl]);
                acDerivedSet[c.acTbl] = true;
                acDerivedTbl = &acDerived[c.acTbl];
            }
            lastDC[i] = 0;
        }
        bitsLeft = 0;
        getBuffer = 0;
        insufficientData = false;
        EOBRUN = 0;
        restartsToGo = restartInterval;
    }
    // process_restart N 0x10138740 / 0x10138d80
    void processRestart() {
        discardedBytes += bitsLeft / 8;
        bitsLeft = 0;
        readRestartMarker();
        for (int i = 0; i < compsInScan; i++) lastDC[i] = 0;
        EOBRUN = 0;
        restartsToGo = restartInterval;
        if (unreadMarker == 0) insufficientData = false;
    }
    // decode_mcu N 0x101387c0
    void decodeMCUHuff(Block** blocks) {
        if (restartInterval && restartsToGo == 0) processRestart();
        if (!insufficientData) {
            int dc[4] = {lastDC[0], lastDC[1], lastDC[2], lastDC[3]};
            for (int b = 0; b < blocksInMCU; b++) {
                int16_t* block = blocks[b]->v;
                int s = huffDecode(*dcCur[b]);
                int r = 0;
                if (s) r = extend(getBits(s), s);
                if (dcNeeded[b]) {
                    int ci = mcuMembership[b];
                    dc[ci] += r;
                    block[0] = (int16_t)dc[ci];
                }
                if (acNeeded[b]) {
                    for (int k = 1; k < 64; k++) {
                        int v = huffDecode(*acCur[b]);
                        int rr = v >> 4;
                        s = v & 15;
                        if (s) {
                            k += rr;
                            int x = extend(getBits(s), s);
                            block[kNatural[k]] = (int16_t)x;
                        } else {
                            if (rr != 15) break;
                            k += 15;
                        }
                    }
                } else {
                    for (int k = 1; k < 64; k++) {
                        int v = huffDecode(*acCur[b]);
                        int rr = v >> 4;
                        s = v & 15;
                        if (s) {
                            k += rr;
                            if (bitsLeft < s) fillBits(s);
                            bitsLeft -= s;
                        } else {
                            if (rr != 15) break;
                            k += 15;
                        }
                    }
                }
            }
            for (int i = 0; i < 4; i++) lastDC[i] = dc[i];
        }
        restartsToGo--;
    }
    // decode_mcu_DC_first N 0x10138e10
    void decodeDCFirst(Block** blocks) {
        if (restartInterval && restartsToGo == 0) processRestart();
        if (!insufficientData) {
            int dc[4] = {lastDC[0], lastDC[1], lastDC[2], lastDC[3]};
            for (int b = 0; b < blocksInMCU; b++) {
                int ci = mcuMembership[b];
                Comp& c = *curComp[ci];
                int s = huffDecode(dcDerived[c.dcTbl]);
                int r = 0;
                if (s) r = extend(getBits(s), s);
                dc[ci] += r;
                blocks[b]->v[0] = (int16_t)(dc[ci] << Al);
            }
            for (int i = 0; i < 4; i++) lastDC[i] = dc[i];
        }
        restartsToGo--;
    }
    // decode_mcu_AC_first N 0x10139050
    void decodeACFirst(Block** blocks) {
        if (restartInterval && restartsToGo == 0) processRestart();
        if (!insufficientData) {
            if (EOBRUN > 0) {
                EOBRUN--;
            } else {
                int16_t* block = blocks[0]->v;
                unsigned eob = 0;
                for (int k = Ss; k <= Se; k++) {
                    int v = huffDecode(*acDerivedTbl);
                    int r = v >> 4;
                    int s = v & 15;
                    if (s) {
                        k += r;
                        int x = extend(getBits(s), s);
                        block[kNatural[k]] = (int16_t)(x << Al);
                    } else {
                        if (r == 15) {
                            k += 15;
                        } else {
                            eob = 1u << r;
                            if (r) eob += (unsigned)getBits(r);
                            eob--;
                            break;
                        }
                    }
                }
                EOBRUN = eob;
            }
        }
        restartsToGo--;
    }
    // decode_mcu_DC_refine N 0x101392a0
    void decodeDCRefine(Block** blocks) {
        if (restartInterval && restartsToGo == 0) processRestart();
        int p1 = 1 << Al;
        for (int b = 0; b < blocksInMCU; b++)
            if (getBit()) blocks[b]->v[0] = (int16_t)(blocks[b]->v[0] | p1);
        restartsToGo--;
    }
    // decode_mcu_AC_refine N 0x10139390 (lst): on a suspension the new nonzeros are undone,
    // with this source there is none
    void decodeACRefine(Block** blocks) {
        int p1 = 1 << Al;
        int m1 = -1 << Al;
        if (restartInterval && restartsToGo == 0) processRestart();
        if (!insufficientData) {
            int16_t* block = blocks[0]->v;
            int k = Ss;
            unsigned eob = EOBRUN;
            if (eob == 0) {
                for (; k <= Se; k++) {
                    int v = huffDecode(*acDerivedTbl);
                    int r = v >> 4;
                    int s = v & 15;
                    if (s) {
                        if (s != 1) warn(0x76);
                        s = getBit() ? p1 : m1;
                    } else {
                        if (r != 15) {
                            eob = 1u << r;
                            if (r) eob += (unsigned)getBits(r);
                            break;
                        }
                    }
                    do {
                        int16_t* coef = block + kNatural[k];
                        if (*coef != 0) {
                            if (getBit()) {
                                if ((*coef & p1) == 0) {
                                    if (*coef >= 0) *coef = (int16_t)(*coef + p1);
                                    else *coef = (int16_t)(*coef + m1);
                                }
                            }
                        } else {
                            if (--r < 0) break;
                        }
                        k++;
                    } while (k <= Se);
                    if (s) block[kNatural[k]] = (int16_t)s;
                }
            }
            if (eob > 0) {
                for (; k <= Se; k++) {
                    int16_t* coef = block + kNatural[k];
                    if (*coef != 0) {
                        if (getBit()) {
                            if ((*coef & p1) == 0) {
                                if (*coef >= 0) *coef = (int16_t)(*coef + p1);
                                else *coef = (int16_t)(*coef + m1);
                            }
                        }
                    }
                }
                eob--;
            }
            EOBRUN = eob;
        }
        restartsToGo--;
    }
    void decodeMCU(Block** blocks) {
        switch (mcu) {
        case Mcu::Huff: decodeMCUHuff(blocks); break;
        case Mcu::DCFirst: decodeDCFirst(blocks); break;
        case Mcu::ACFirst: decodeACFirst(blocks); break;
        case Mcu::DCRefine: decodeDCRefine(blocks); break;
        case Mcu::ACRefine: decodeACRefine(blocks); break;
        }
    }

    // ---- the inverse DCT ----
    // start_pass N 0x10139a70: ISLOW (dct_method 0), the multipliers are the quant values
    void idctStartPass() {
        for (Comp& c : comps) {
            int ci = c.index;
            if (c.dctScaled != 8) errexit(7);
            if (!c.needed || curMethod[(size_t)ci] == 0 || !c.quant) continue;
            curMethod[(size_t)ci] = 0;
            for (int i = 0; i < 64; i++) dctMult[(size_t)ci][(size_t)i] = c.quant->q[i];
        }
    }
    // jpeg_idct_islow N 0x1013d520 (lst)
    void idctIslow(const Comp& c, const int16_t* coef, Row* out, int col) {
        const int* q = dctMult[(size_t)c.index].data();
        int ws[64];
        Sample* range = rangeLimit + 128;
        const int16_t* in = coef;
        int* w = ws;
        for (int ctr = 8; ctr > 0; ctr--, in++, q++, w++) {
            if (in[8] == 0 && in[16] == 0 && in[24] == 0 && in[32] == 0 && in[40] == 0 && in[48] == 0 && in[56] == 0) {
                int dc = (in[0] * q[0]) << 2;
                for (int i = 0; i < 8; i++) w[i * 8] = dc;
                continue;
            }
            int z2 = in[16] * q[16], z3 = in[48] * q[48];
            int z1 = (z2 + z3) * 4433;
            int tmp2 = z1 + z3 * -15137;
            int tmp3 = z1 + z2 * 6270;
            z2 = in[0] * q[0];
            z3 = in[32] * q[32];
            int tmp0 = (z2 + z3) << 13;
            int tmp1 = (z2 - z3) << 13;
            int tmp10 = tmp0 + tmp3, tmp13 = tmp0 - tmp3, tmp11 = tmp1 + tmp2, tmp12 = tmp1 - tmp2;
            tmp0 = in[56] * q[56];
            tmp1 = in[40] * q[40];
            tmp2 = in[24] * q[24];
            tmp3 = in[8] * q[8];
            z1 = tmp0 + tmp3;
            z2 = tmp1 + tmp2;
            z3 = tmp0 + tmp2;
            int z4 = tmp1 + tmp3;
            int z5 = (z3 + z4) * 9633;
            tmp0 *= 2446;
            tmp1 *= 16819;
            tmp2 *= 25172;
            tmp3 *= 12299;
            z1 *= -7373;
            z2 *= -20995;
            z3 = z3 * -16069 + z5;
            z4 = z4 * -3196 + z5;
            tmp0 += z1 + z3;
            tmp1 += z2 + z4;
            tmp2 += z2 + z3;
            tmp3 += z1 + z4;
            w[0] = (tmp10 + tmp3 + 0x400) >> 11;
            w[56] = (tmp10 - tmp3 + 0x400) >> 11;
            w[8] = (tmp11 + tmp2 + 0x400) >> 11;
            w[48] = (tmp11 - tmp2 + 0x400) >> 11;
            w[16] = (tmp12 + tmp1 + 0x400) >> 11;
            w[40] = (tmp12 - tmp1 + 0x400) >> 11;
            w[24] = (tmp13 + tmp0 + 0x400) >> 11;
            w[32] = (tmp13 - tmp0 + 0x400) >> 11;
        }
        w = ws;
        for (int ctr = 0; ctr < 8; ctr++, w += 8) {
            Sample* o = out[ctr] + col;
            if (w[1] == 0 && w[2] == 0 && w[3] == 0 && w[4] == 0 && w[5] == 0 && w[6] == 0 && w[7] == 0) {
                Sample dc = range[((w[0] + 16) >> 5) & 0x3ff];
                for (int i = 0; i < 8; i++) o[i] = dc;
                continue;
            }
            int z2 = w[2], z3 = w[6];
            int z1 = (z2 + z3) * 4433;
            int tmp2 = z1 + z3 * -15137;
            int tmp3 = z1 + z2 * 6270;
            int tmp0 = (w[0] + w[4]) << 13;
            int tmp1 = (w[0] - w[4]) << 13;
            int tmp10 = tmp0 + tmp3, tmp13 = tmp0 - tmp3, tmp11 = tmp1 + tmp2, tmp12 = tmp1 - tmp2;
            tmp0 = w[7];
            tmp1 = w[5];
            tmp2 = w[3];
            tmp3 = w[1];
            z1 = tmp0 + tmp3;
            z2 = tmp1 + tmp2;
            z3 = tmp0 + tmp2;
            int z4 = tmp1 + tmp3;
            int z5 = (z3 + z4) * 9633;
            tmp0 *= 2446;
            tmp1 *= 16819;
            tmp2 *= 25172;
            tmp3 *= 12299;
            z1 *= -7373;
            z2 *= -20995;
            z3 = z3 * -16069 + z5;
            z4 = z4 * -3196 + z5;
            tmp0 += z1 + z3;
            tmp1 += z2 + z4;
            tmp2 += z2 + z3;
            tmp3 += z1 + z4;
            o[0] = range[((tmp10 + tmp3 + 0x20000) >> 18) & 0x3ff];
            o[7] = range[((tmp10 - tmp3 + 0x20000) >> 18) & 0x3ff];
            o[1] = range[((tmp11 + tmp2 + 0x20000) >> 18) & 0x3ff];
            o[6] = range[((tmp11 - tmp2 + 0x20000) >> 18) & 0x3ff];
            o[2] = range[((tmp12 + tmp1 + 0x20000) >> 18) & 0x3ff];
            o[5] = range[((tmp12 - tmp1 + 0x20000) >> 18) & 0x3ff];
            o[3] = range[((tmp13 + tmp0 + 0x20000) >> 18) & 0x3ff];
            o[4] = range[((tmp13 - tmp0 + 0x20000) >> 18) & 0x3ff];
        }
    }

    // ---- the coefficient controller ----
    // jinit_d_coef_controller N 0x101380e0
    void coefInit(bool fullBuffer) {
        if (fullBuffer) {
            wholeImage.resize(comps.size());
            wholeWidth.resize(comps.size());
            for (Comp& c : comps) {
                int accessRows = c.v;
                if (progressive) accessRows *= 3;
                int w = roundUp(c.widthInBlocks, c.h);
                int h = roundUp(c.heightInBlocks, c.v);
                (void)accessRows;
                wholeWidth[(size_t)c.index] = w;
                wholeImage[(size_t)c.index].assign((size_t)w * (size_t)h, Block{});
            }
            coefOut = Out::Data;
        } else {
            mcuStore.assign(10, Block{});
            for (int i = 0; i < 10; i++) mcuBuffer[i] = &mcuStore[(size_t)i];
            coefOut = Out::OnePass;
        }
    }
    // start_iMCU_row N 0x10137220
    void startIMCURow() {
        if (compsInScan > 1) mcuRowsPerIMCU = 1;
        else if (inputIMCURow < totalIMCURows - 1) mcuRowsPerIMCU = curComp[0]->v;
        else mcuRowsPerIMCU = curComp[0]->lastRowHeight;
        mcuCtr = 0;
        mcuVertOffset = 0;
    }
    void coefStartInputPass() {
        inputIMCURow = 0;
        startIMCURow();
    }
    // consume_data N 0x10137520: one iMCU row of the scan into the whole image arrays; 3 = row
    // completed, 4 = scan completed
    int coefConsumeData() {
        // dummy_consume_data 0x10137510: JPEG_SUSPENDED
        if (coefOut == Out::OnePass) return 0;
        for (int yoffset = mcuVertOffset; yoffset < mcuRowsPerIMCU; yoffset++) {
            for (int col = mcuCtr; col < mcusPerRow; col++) {
                int blkn = 0;
                Block* blocks[10];
                for (int ci = 0; ci < compsInScan; ci++) {
                    Comp& c = *curComp[ci];
                    int startCol = col * c.mcuWidth;
                    for (int yi = 0; yi < c.mcuHeight; yi++) {
                        size_t row = (size_t)(inputIMCURow * c.v + yoffset + yi);
                        for (int xi = 0; xi < c.mcuWidth; xi++)
                            blocks[blkn++] = &wholeImage[(size_t)c.index][row * (size_t)wholeWidth[(size_t)c.index] +
                                                                       (size_t)(startCol + xi)];
                    }
                }
                decodeMCU(blocks);
            }
            mcuCtr = 0;
        }
        inputIMCURow++;
        if (inputIMCURow < totalIMCURows) {
            startIMCURow();
            return 3;
        }
        finishInputPass();
        return 4;
    }
    // decompress_onepass N 0x10137280
    int decompressOnepass(std::vector<Row*>& out) {
        int lastMCUCol = mcusPerRow - 1;
        int lastIMCURow = totalIMCURows - 1;
        for (int yoffset = mcuVertOffset; yoffset < mcuRowsPerIMCU; yoffset++) {
            for (int col = mcuCtr; col <= lastMCUCol; col++) {
                for (int i = 0; i < blocksInMCU; i++) std::memset(&mcuStore[(size_t)i], 0, sizeof(Block));
                decodeMCU(mcuBuffer);
                int blkn = 0;
                for (int ci = 0; ci < compsInScan; ci++) {
                    Comp& c = *curComp[ci];
                    if (!c.needed) {
                        blkn += c.mcuBlocks;
                        continue;
                    }
                    int useful = col < lastMCUCol ? c.mcuWidth : c.lastColWidth;
                    Row* outp = out[(size_t)c.index] + (size_t)(yoffset * c.dctScaled);
                    int startCol = col * c.mcuSampleWidth;
                    for (int yi = 0; yi < c.mcuHeight; yi++) {
                        if (inputIMCURow < lastIMCURow || yoffset + yi < c.lastRowHeight) {
                            int oc = startCol;
                            for (int xi = 0; xi < useful; xi++) {
                                idctIslow(c, mcuBuffer[blkn + xi]->v, outp, oc);
                                oc += c.dctScaled;
                            }
                        }
                        blkn += c.mcuWidth;
                        outp += c.dctScaled;
                    }
                }
            }
            mcuCtr = 0;
        }
        outputIMCURow++;
        inputIMCURow++;
        if (inputIMCURow < totalIMCURows) {
            startIMCURow();
            return 3;
        }
        finishInputPass();
        return 4;
    }
    // smoothing_ok N 0x101378e0
    bool smoothingOk() {
        if (!progressive || !hasCoefBits) return false;
        coefBitsLatch.assign(comps.size(), {});
        bool useful = false;
        for (Comp& c : comps) {
            QTable* q = c.quant;
            if (!q || q->q[0] == 0 || q->q[1] == 0 || q->q[8] == 0 || q->q[16] == 0 || q->q[9] == 0 || q->q[2] == 0)
                return false;
            auto& cb = coefBits[(size_t)c.index];
            if (cb[0] < 0) return false;
            for (int k = 1; k <= 5; k++) {
                coefBitsLatch[(size_t)c.index][(size_t)k] = cb[(size_t)k];
                if (cb[(size_t)k] != 0) useful = true;
            }
        }
        return useful;
    }
    // start_output_pass N 0x10138090: block smoothing is on by default
    void coefStartOutputPass() {
        if (!wholeImage.empty()) coefOut = smoothingOk() ? Out::Smooth : Out::Data;
        outputIMCURow = 0;
    }
    // decompress_data N 0x10137750
    int decompressData(std::vector<Row*>& out) {
        int lastIMCURow = totalIMCURows - 1;
        while (inputScanNumber < outputScanNumber ||
               (inputScanNumber == outputScanNumber && inputIMCURow <= outputIMCURow)) {
            if (consumeInput() == 0) return 0;
        }
        for (Comp& c : comps) {
            if (!c.needed) continue;
            int blockRows;
            if (outputIMCURow < lastIMCURow) blockRows = c.v;
            else {
                blockRows = (int)((unsigned)c.heightInBlocks % (unsigned)c.v);
                if (blockRows == 0) blockRows = c.v;
            }
            Row* outp = out[(size_t)c.index];
            for (int br = 0; br < blockRows; br++) {
                size_t row = (size_t)(outputIMCURow * c.v + br);
                int oc = 0;
                for (int bc = 0; bc < c.widthInBlocks; bc++) {
                    idctIslow(c, wholeImage[(size_t)c.index][row * (size_t)wholeWidth[(size_t)c.index] + (size_t)bc].v, outp, oc);
                    oc += c.dctScaled;
                }
                outp += c.dctScaled;
            }
        }
        outputIMCURow++;
        return outputIMCURow < totalIMCURows ? 3 : 4;
    }
    // decompress_smooth_data N 0x10137a40 (lst)
    int decompressSmooth(std::vector<Row*>& out) {
        int lastIMCURow = totalIMCURows - 1;
        while (inputScanNumber <= outputScanNumber && !eoiReached) {
            if (inputScanNumber == outputScanNumber) {
                int delta = Ss == 0 ? 1 : 0;
                if (inputIMCURow > outputIMCURow + delta) break;
            }
            if (consumeInput() == 0) return 0;
        }
        for (Comp& c : comps) {
            if (!c.needed) continue;
            int blockRows, accessRows;
            bool lastRow;
            if (outputIMCURow < lastIMCURow) {
                blockRows = c.v;
                accessRows = blockRows * 2;
                lastRow = false;
            } else {
                blockRows = (int)((unsigned)c.heightInBlocks % (unsigned)c.v);
                if (blockRows == 0) blockRows = c.v;
                accessRows = blockRows;
                lastRow = true;
            }
            (void)accessRows;
            bool firstRow = outputIMCURow == 0;
            auto& img = wholeImage[(size_t)c.index];
            size_t ww = (size_t)wholeWidth[(size_t)c.index];
            const QTable* q = c.quant;
            int Q00 = q->q[0], Q01 = q->q[1], Q10 = q->q[8], Q20 = q->q[16], Q11 = q->q[9], Q02 = q->q[2];
            auto& cbits = coefBitsLatch[(size_t)c.index];
            Row* outp = out[(size_t)c.index];
            for (int br = 0; br < blockRows; br++) {
                int r = outputIMCURow * c.v + br;
                int prevR = (firstRow && br == 0) ? r : r - 1;
                int nextR = (lastRow && br == blockRows - 1) ? r : r + 1;
                int last = c.widthInBlocks - 1;
                auto at = [&](int rr, int cc) -> const int16_t* { return img[(size_t)rr * ww + (size_t)cc].v; };
                int DC1, DC2, DC3, DC4, DC5, DC6, DC7, DC8, DC9;
                DC1 = DC2 = DC3 = at(prevR, 0)[0];
                DC4 = DC5 = DC6 = at(r, 0)[0];
                DC7 = DC8 = DC9 = at(nextR, 0)[0];
                int oc = 0;
                for (int bc = 0; bc <= last; bc++) {
                    Block ws;
                    std::memcpy(ws.v, at(r, bc), sizeof(Block));
                    if (bc < last) {
                        DC3 = at(prevR, bc + 1)[0];
                        DC6 = at(r, bc + 1)[0];
                        DC9 = at(nextR, bc + 1)[0];
                    }
                    auto pred = [&](int num, int qq, int Alb) {
                        int p;
                        if (num >= 0) {
                            p = ((qq << 7) + num) / (qq << 8);
                            if (Alb > 0 && p >= (1 << Alb)) p = (1 << Alb) - 1;
                        } else {
                            p = ((qq << 7) - num) / (qq << 8);
                            if (Alb > 0 && p >= (1 << Alb)) p = (1 << Alb) - 1;
                            p = -p;
                        }
                        return (int16_t)p;
                    };
                    int Alb;
                    if ((Alb = cbits[1]) != 0 && ws.v[1] == 0) ws.v[1] = pred(36 * Q00 * (DC4 - DC6), Q01, Alb);
                    if ((Alb = cbits[2]) != 0 && ws.v[8] == 0) ws.v[8] = pred(36 * Q00 * (DC2 - DC8), Q10, Alb);
                    if ((Alb = cbits[3]) != 0 && ws.v[16] == 0) ws.v[16] = pred(9 * Q00 * (DC2 + DC8 - 2 * DC5), Q20, Alb);
                    if ((Alb = cbits[4]) != 0 && ws.v[9] == 0)
                        ws.v[9] = pred(5 * Q00 * (DC1 - DC3 - DC7 + DC9), Q11, Alb);
                    if ((Alb = cbits[5]) != 0 && ws.v[2] == 0) ws.v[2] = pred(9 * Q00 * (DC4 + DC6 - 2 * DC5), Q02, Alb);
                    idctIslow(c, ws.v, outp, oc);
                    DC1 = DC2;
                    DC2 = DC3;
                    DC4 = DC5;
                    DC5 = DC6;
                    DC7 = DC8;
                    DC8 = DC9;
                    oc += c.dctScaled;
                }
                outp += c.dctScaled;
            }
        }
        outputIMCURow++;
        return outputIMCURow < totalIMCURows ? 3 : 4;
    }
    int coefDecompress(std::vector<Row*>& out) {
        switch (coefOut) {
        case Out::OnePass: return decompressOnepass(out);
        case Out::Data: return decompressData(out);
        default: return decompressSmooth(out);
        }
    }

    // ---- the main controller (jinit_d_main_controller N 0x101370f0) ----
    std::vector<std::vector<Row>> funny[2];
    void mainInit() {
        size_t n = comps.size();
        mainBuf.resize(n);
        int ngroups = minDCTScaled;
        if (needContextRows) {
            if (minDCTScaled < 2) errexit(0x2f);
            ngroups = minDCTScaled + 2;
            // make_funny_pointers' lists (N 0x10136b00): rgroup * (M + 4) each
            for (int k = 0; k < 2; k++) funny[k].resize(n);
        }
        for (Comp& c : comps) {
            int rgroup = (c.v * c.dctScaled) / minDCTScaled;
            mainBuf[(size_t)c.index].alloc((size_t)(c.widthInBlocks * c.dctScaled), (size_t)(rgroup * ngroups));
            if (needContextRows)
                for (int k = 0; k < 2; k++) funny[k][(size_t)c.index].assign((size_t)(rgroup * (minDCTScaled + 4)), nullptr);
        }
    }
    // the lists point rgroup rows into each: xbuffer = list + rgroup
    Row* xb(int k, int ci) {
        int rgroup = (comps[(size_t)ci].v * comps[(size_t)ci].dctScaled) / minDCTScaled;
        return funny[k][(size_t)ci].data() + rgroup;
    }
    // make_funny_pointers N 0x10136bb0
    void makeFunny() {
        int M = minDCTScaled;
        for (Comp& c : comps) {
            int rgroup = (c.v * c.dctScaled) / minDCTScaled;
            Row* x0 = xb(0, c.index);
            Row* x1 = xb(1, c.index);
            Row* buf = mainBuf[(size_t)c.index].rows.data();
            for (int i = 0; i < rgroup * (M + 2); i++) x0[i] = x1[i] = buf[i];
            for (int i = 0; i < rgroup * 2; i++) {
                x1[rgroup * (M - 2) + i] = buf[rgroup * M + i];
                x1[rgroup * M + i] = buf[rgroup * (M - 2) + i];
            }
            for (int i = 0; i < rgroup; i++) x0[i - rgroup] = x0[0];
        }
    }
    // set_wraparound_pointers N 0x10136d00
    void setWraparound() {
        int M = minDCTScaled;
        for (Comp& c : comps) {
            int rgroup = (c.v * c.dctScaled) / minDCTScaled;
            Row* x0 = xb(0, c.index);
            Row* x1 = xb(1, c.index);
            for (int i = 0; i < rgroup; i++) {
                x0[i - rgroup] = x0[rgroup * (M + 1) + i];
                x1[i - rgroup] = x1[rgroup * (M + 1) + i];
                x0[rgroup * (M + 2) + i] = x0[i];
                x1[rgroup * (M + 2) + i] = x1[i];
            }
        }
    }
    // set_bottom_pointers N 0x10136de0
    void setBottom() {
        for (Comp& c : comps) {
            int igroup = c.v * c.dctScaled;
            int rgroup = igroup / minDCTScaled;
            int rows = (int)((unsigned)c.dsHeight % (unsigned)igroup);
            if (rows == 0) rows = igroup;
            if (c.index == 0) rowgroupsAvail = (unsigned)((rows - 1) / rgroup + 1);
            Row* x = xb(whichFunny, c.index);
            for (int i = 0; i < rgroup * 2; i++) x[rows + i] = x[rows - 1];
        }
    }
    // start_pass_main N 0x10137070 (JBUF_PASS_THRU)
    void mainStartPass() {
        if (needContextRows) {
            contextRows = true;
            makeFunny();
            whichFunny = 0;
            contextState = 0;
            iMCURowCtr = 0;
        } else {
            contextRows = false;
        }
        bufferFull = false;
        rowgroupCtr = 0;
    }
    std::vector<Row*> plainPtrs() {
        std::vector<Row*> p(comps.size());
        for (Comp& c : comps) p[(size_t)c.index] = mainBuf[(size_t)c.index].rows.data();
        return p;
    }
    std::vector<Row*> funnyPtrs(int k) {
        std::vector<Row*> p(comps.size());
        for (Comp& c : comps) p[(size_t)c.index] = xb(k, c.index);
        return p;
    }
    // process_data_simple_main N 0x10136e90
    void processSimple(Row* outBuf, unsigned& outRowCtr, unsigned outRowsAvail) {
        if (!bufferFull) {
            auto p = plainPtrs();
            if (!coefDecompress(p)) return;
            bufferFull = true;
        }
        unsigned groups = (unsigned)minDCTScaled;
        auto p = plainPtrs();
        upsample(p, rowgroupCtr, groups, outBuf, outRowCtr, outRowsAvail);
        if (rowgroupCtr >= groups) {
            bufferFull = false;
            rowgroupCtr = 0;
        }
    }
    // process_data_context_main N 0x10136f00
    void processContext(Row* outBuf, unsigned& outRowCtr, unsigned outRowsAvail) {
        if (!bufferFull) {
            auto p = funnyPtrs(whichFunny);
            if (!coefDecompress(p)) return;
            bufferFull = true;
            iMCURowCtr++;
        }
        switch (contextState) {
        case 2: {
            auto p = funnyPtrs(whichFunny);
            upsample(p, rowgroupCtr, rowgroupsAvail, outBuf, outRowCtr, outRowsAvail);
            if (rowgroupCtr < rowgroupsAvail) return;
            contextState = 0;
            if (outRowCtr >= outRowsAvail) return;
        }
            [[fallthrough]];
        case 0:
            rowgroupCtr = 0;
            rowgroupsAvail = (unsigned)(minDCTScaled - 1);
            if (iMCURowCtr == totalIMCURows) setBottom();
            contextState = 1;
            [[fallthrough]];
        case 1: {
            auto p = funnyPtrs(whichFunny);
            upsample(p, rowgroupCtr, rowgroupsAvail, outBuf, outRowCtr, outRowsAvail);
            if (rowgroupCtr < rowgroupsAvail) return;
            if (iMCURowCtr == 1) setWraparound();
            whichFunny ^= 1;
            bufferFull = false;
            rowgroupCtr = (unsigned)(minDCTScaled + 1);
            rowgroupsAvail = (unsigned)(minDCTScaled + 2);
            contextState = 2;
        }
        }
    }

    // ---- the upsampler (jinit_upsampler N 0x1013a650) ----
    void upsampleInit() {
        if (ccir601) errexit(0x19);
        bool doFancy = minDCTScaled > 1;  // do_fancy_upsampling is on
        size_t n = comps.size();
        colorBuf.resize(n);
        upMethod.assign(n, 0);
        rowgroupHeight.assign(n, 0);
        hExpand.assign(n, 0);
        vExpand.assign(n, 0);
        needContextRows = false;
        for (Comp& c : comps) {
            int hIn = (c.h * c.dctScaled) / minDCTScaled;
            int vIn = (c.v * c.dctScaled) / minDCTScaled;
            int hOut = maxH, vOut = maxV;
            size_t ci = (size_t)c.index;
            rowgroupHeight[ci] = vIn;
            if (!c.needed) {
                upMethod[ci] = 0;
                continue;
            }
            if (hIn == hOut && vIn == vOut) {
                upMethod[ci] = 1;
                continue;
            }
            if (hIn * 2 == hOut && vIn == vOut) {
                upMethod[ci] = (doFancy && c.dsWidth > 2) ? 5 : 3;
            } else if (hIn * 2 == hOut && vIn * 2 == vOut) {
                if (doFancy && c.dsWidth > 2) {
                    upMethod[ci] = 6;
                    needContextRows = true;
                } else {
                    upMethod[ci] = 4;
                }
            } else if (hOut % hIn == 0 && vOut % vIn == 0) {
                upMethod[ci] = 2;
                hExpand[ci] = (uint8_t)(hOut / hIn);
                vExpand[ci] = (uint8_t)(vOut / vIn);
            } else {
                errexit(0x26);
            }
            colorBuf[ci].alloc((size_t)roundUp(outputWidth, maxH), (size_t)maxV);
        }
    }
    // start_pass_upsample N 0x1013a180
    void upsampleStartPass() {
        nextRowOut = maxV;
        rowsToGo = (unsigned)outputHeight;
    }
    // sep_upsample N 0x1013a1a0
    void upsample(std::vector<Row*>& in, unsigned& inGroupCtr, unsigned inGroupsAvail, Row* out, unsigned& outRowCtr,
                  unsigned outRowsAvail) {
        (void)inGroupsAvail;
        std::vector<Row*> colorPtrs(comps.size());
        if (nextRowOut >= maxV) {
            for (Comp& c : comps) {
                size_t ci = (size_t)c.index;
                Row* inp = in[ci] + (size_t)(inGroupCtr * (unsigned)rowgroupHeight[ci]);
                upsampleComp(c, inp, ci);
            }
            nextRowOut = 0;
        }
        unsigned numRows = (unsigned)(maxV - nextRowOut);
        if (numRows > rowsToGo) numRows = rowsToGo;
        unsigned room = outRowsAvail - outRowCtr;
        if (numRows > room) numRows = room;
        colorConvert(nextRowOut, out + outRowCtr, (int)numRows);
        outRowCtr += numRows;
        rowsToGo -= numRows;
        nextRowOut += (int)numRows;
        if (nextRowOut >= maxV) inGroupCtr++;
    }
    // the per component methods: fullsize 0x1013a270 points at the input rows, noop 0x1013a280
    // gives none, int_upsample 0x1013a290, h2v1 0x1013a370, h2v2 0x1013a3d0, h2v1 fancy
    // 0x1013a440, h2v2 fancy 0x1013a510
    std::vector<Row> convIn[10];
    void upsampleComp(Comp& c, Row* inp, size_t ci) {
        int m = upMethod[ci];
        std::vector<Row>& dst = convIn[ci];
        dst.assign((size_t)maxV, nullptr);
        if (m == 1) {
            for (int i = 0; i < maxV; i++) dst[(size_t)i] = inp[i];
            return;
        }
        if (m == 0) {
            for (int i = 0; i < maxV; i++) dst[(size_t)i] = nullptr;
            return;
        }
        Row* ob = colorBuf[ci].rows.data();
        for (int i = 0; i < maxV; i++) dst[(size_t)i] = ob[i];
        int outW = outputWidth;
        if (m == 2) {
            int hE = hExpand[ci], vE = vExpand[ci];
            int inrow = 0;
            for (int outrow = 0; outrow < maxV; outrow += vE, inrow++) {
                Sample* ip = inp[inrow];
                Sample* op = ob[outrow];
                Sample* end = op + outW;
                while (op < end) {
                    Sample v = *ip++;
                    for (int h = hE; h > 0; h--) *op++ = v;
                }
                for (int k = 1; k < vE; k++) std::memcpy(ob[outrow + k], ob[outrow], (size_t)outW);
            }
        } else if (m == 3) {
            for (int r = 0; r < maxV; r++) {
                Sample* ip = inp[r];
                Sample* op = ob[r];
                Sample* end = op + outW;
                while (op < end) {
                    Sample v = *ip++;
                    *op++ = v;
                    *op++ = v;
                }
            }
        } else if (m == 4) {
            int inrow = 0;
            for (int outrow = 0; outrow < maxV; outrow += 2, inrow++) {
                Sample* ip = inp[inrow];
                Sample* op = ob[outrow];
                Sample* end = op + outW;
                while (op < end) {
                    Sample v = *ip++;
                    *op++ = v;
                    *op++ = v;
                }
                std::memcpy(ob[outrow + 1], ob[outrow], (size_t)outW);
            }
        } else if (m == 5) {
            for (int r = 0; r < maxV; r++) {
                Sample* ip = inp[r];
                Sample* op = ob[r];
                int v = *ip++;
                *op++ = (Sample)v;
                *op++ = (Sample)((v * 3 + ip[0] + 2) >> 2);
                for (int col = c.dsWidth - 2; col > 0; col--) {
                    v = *ip++ * 3;
                    *op++ = (Sample)((v + ip[-2] + 1) >> 2);
                    *op++ = (Sample)((v + ip[0] + 2) >> 2);
                }
                v = *ip;
                *op++ = (Sample)((v * 3 + ip[-1] + 1) >> 2);
                *op++ = (Sample)v;
            }
        } else if (m == 6) {
            int inrow = 0, outrow = 0;
            while (outrow < maxV) {
                for (int v = 0; v < 2; v++) {
                    Sample* i0 = inp[inrow];
                    Sample* i1 = v == 0 ? inp[inrow - 1] : inp[inrow + 1];
                    Sample* op = ob[outrow++];
                    int thiscolsum = *i0++ * 3 + *i1++;
                    int nextcolsum = *i0++ * 3 + *i1++;
                    *op++ = (Sample)((thiscolsum * 4 + 8) >> 4);
                    *op++ = (Sample)((thiscolsum * 3 + nextcolsum + 7) >> 4);
                    int lastcolsum = thiscolsum;
                    thiscolsum = nextcolsum;
                    for (int col = c.dsWidth - 2; col > 0; col--) {
                        nextcolsum = *i0++ * 3 + *i1++;
                        *op++ = (Sample)((thiscolsum * 3 + lastcolsum + 8) >> 4);
                        *op++ = (Sample)((thiscolsum * 3 + nextcolsum + 7) >> 4);
                        lastcolsum = thiscolsum;
                        thiscolsum = nextcolsum;
                    }
                    *op++ = (Sample)((thiscolsum * 3 + lastcolsum + 8) >> 4);
                    *op++ = (Sample)((thiscolsum * 4 + 7) >> 4);
                }
                inrow++;
            }
        }
    }

    // ---- the colour deconverter (jinit_color_deconverter N 0x1013acc0) ----
    void colorInit() {
        switch (jpegColorSpace) {
        case 1: if (numComponents != 1) errexit(10); break;
        case 2: case 3: if (numComponents != 3) errexit(10); break;
        case 4: case 5: if (numComponents != 4) errexit(10); break;
        default: if (numComponents < 1) errexit(10);
        }
        int ocs = outColorSpace;
        if (ocs == 1) {
            outColorComponents = 1;
            if (jpegColorSpace == 1 || jpegColorSpace == 3) {
                ccMethod = 1;
                for (int ci = 1; ci < numComponents; ci++) comps[(size_t)ci].needed = false;
            } else {
                errexit(0x1b);
            }
        } else if (ocs == 2) {
            outColorComponents = 3;
            if (jpegColorSpace == 3) {
                ccMethod = 2;
                buildYccTable();
            } else if (jpegColorSpace == 1) {
                ccMethod = 3;
            } else if (jpegColorSpace == 2) {
                ccMethod = 0;
            } else {
                errexit(0x1b);
            }
        } else if (ocs == 4) {
            outColorComponents = 4;
            if (jpegColorSpace == 5) {
                ccMethod = 4;
                buildYccTable();
            } else if (jpegColorSpace == 4) {
                ccMethod = 0;
            } else {
                errexit(0x1b);
            }
        } else if (ocs == jpegColorSpace) {
            outColorComponents = numComponents;
            ccMethod = 0;
        } else {
            errexit(0x1b);
        }
        outputComponents = outColorComponents;
    }
    // build_ycc_rgb_table N 0x1013a840
    void buildYccTable() {
        CrR.resize(256);
        CbB.resize(256);
        CrG.resize(256);
        CbG.resize(256);
        int crr = -0xb2f480, cbb = -0xe25100, crg = 0x5b6900, cbg = 0x2c8d00;
        for (int i = 0; i < 256; i++) {
            CrR[(size_t)i] = crr >> 16;
            CbB[(size_t)i] = cbb >> 16;
            CrG[(size_t)i] = crg;
            CbG[(size_t)i] = cbg;
            crg -= 0xb6d2;
            cbg -= 0x581a;
            crr += 0x166e9;
            cbb += 0x1c5a2;
        }
    }
    // the methods: null_convert 0x1013aa30, grayscale_convert 0x1013aac0, ycc_rgb_convert
    // 0x1013a910, gray_rgb_convert 0x1013aaf0, ycck_cmyk_convert 0x1013ab50
    void colorConvert(int inRow, Row* out, int numRows) {
        Sample* range = rangeLimit;
        int w = outputWidth;
        for (int r = 0; r < numRows; r++) {
            Sample* op = out[r];
            int row = inRow + r;
            auto in = [&](int ci) { return convIn[ci][(size_t)row]; };
            switch (ccMethod) {
            case 0:
                for (int ci = 0; ci < numComponents; ci++) {
                    Sample* ip = in(ci);
                    Sample* o = op + ci;
                    for (int col = 0; col < w; col++, o += numComponents) *o = ip[col];
                }
                break;
            case 1: std::memcpy(op, in(0), (size_t)w); break;
            case 2: {
                Sample *y = in(0), *cb = in(1), *cr = in(2);
                for (int col = 0; col < w; col++) {
                    int Y = y[col], Cb = cb[col], Cr = cr[col];
                    op[0] = range[Y + CrR[(size_t)Cr]];
                    op[1] = range[Y + ((CbG[(size_t)Cb] + CrG[(size_t)Cr]) >> 16)];
                    op[2] = range[Y + CbB[(size_t)Cb]];
                    op += 3;
                }
                break;
            }
            case 3: {
                Sample* y = in(0);
                for (int col = 0; col < w; col++, op += 3) op[0] = op[1] = op[2] = y[col];
                break;
            }
            case 4: {
                Sample *y = in(0), *cb = in(1), *cr = in(2), *k = in(3);
                for (int col = 0; col < w; col++) {
                    int Y = y[col], Cb = cb[col], Cr = cr[col];
                    op[0] = range[255 - (Y + CrR[(size_t)Cr])];
                    op[1] = range[255 - (Y + ((CbG[(size_t)Cb] + CrG[(size_t)Cr]) >> 16))];
                    op[2] = range[255 - (Y + CbB[(size_t)Cb])];
                    op[3] = k[col];
                    op += 4;
                }
                break;
            }
            }
        }
    }

    // ---- jpeg_read_header N 0x10132d90 + jpeg_start_decompress N 0x10132780 ----
    void readHeader() {
        globalState = 200;
        if (consumeMarkers() == 1) {
            defaultParms();
            globalState = 0xca;
            return;
        }
        // JPEG_REACHED_EOI with require_image: JERR_NO_IMAGE
        errexit(0x33);
    }
    void startDecompress() {
        // master_selection N 0x10133490
        calcOutputDimensions();
        prepareRangeLimit();
        colorInit();
        upsampleInit();
        dctMult.assign(comps.size(), {});
        curMethod.assign(comps.size(), -1);
        if (arith) errexit(1);
        if (progressive) {
            coefBits.assign(comps.size(), {});
            for (auto& cb : coefBits) cb.fill(-1);
            hasCoefBits = true;
        }
        coefInit(hasMultipleScans);
        mainInit();
        // start_input_pass of the first scan
        startInputPass();
        globalState = 0xcb;
        if (hasMultipleScans) {
            for (;;) {
                int r = consumeInput();
                if (r == 0) return;
                if (r == 2) break;
            }
        }
        outputScanNumber = inputScanNumber;
        // output_pass_setup N 0x10132450 -> prepare_for_output_pass N 0x10133660
        idctStartPass();
        coefStartOutputPass();
        upsampleStartPass();
        mainStartPass();
        outputScanline = 0;
        globalState = 0xcd;
    }
    // jpeg_read_scanlines N 0x10132520, one row
    void readScanline(Row out) {
        if (outputScanline >= outputHeight) {
            warn(0x7b);
            return;
        }
        unsigned ctr = 0;
        Row rows[1] = {out};
        if (contextRows) processContext(rows, ctr, 1);
        else processSimple(rows, ctr, 1);
        outputScanline += (int)ctr;
    }
    // jpeg_finish_decompress N 0x10132cc0: the rest of the file read to EOI
    void finish() {
        if (outputScanline < outputHeight) errexit(0x43);
        while (!eoiReached) {
            if (consumeInput() == 0) break;
        }
    }
};

}

JpegImage jpegDecompress(const std::string& data, int bpp) {
    JpegImage img;
    Dec d;
    d.file = &data;
    std::vector<uint8_t> row;
    size_t at = 0;
    try {
        d.readHeader();
        d.startDecompress();
        img.width = d.outputWidth;
        img.height = d.outputHeight;
        // JPEG::decompress N 0x100c2e50: new[w * h * 2] and one new[w * 3] row; each scanline's
        // pixels are taken as 3 bytes r, g, b whatever the output components (a gray picture
        // leaves the last 2w bytes of the row as the new[] left them, a cmyk one writes 4w)
        img.pixels.assign((size_t)img.width * (size_t)img.height * 2, 0);
        row.assign((size_t)img.width * (size_t)std::max(3, d.outputComponents), 0);
        if (d.outputComponents > 3 && objects::strictMode())
            objects::strictCrash("JPEG::decompress 0x100c2e50 (4 components into a 3 byte row)");
        while (d.outputScanline < d.outputHeight) {
            int before = d.outputScanline;
            d.readScanline(row.data());
            if (d.outputScanline == before) {
                // no row came: the dll's loop would go on writing past the buffer
                if (objects::strictMode()) objects::strictCrash("JPEG::decompress 0x100c2e50 (no row)");
                img.failed = true;
                break;
            }
            for (int x = 0; x < img.width; x++) {
                uint8_t r = row[(size_t)x * 3], g = row[(size_t)x * 3 + 1], b = row[(size_t)x * 3 + 2];
                uint16_t v;
                if (bpp == 15) v = (uint16_t)(((((r >> 3) << 5) | (g >> 3)) << 5) | (b >> 3));
                else v = (uint16_t)(((((r >> 3) << 6) | (g >> 2)) << 5) | (b >> 3));
                img.pixels[at++] = (uint8_t)v;
                img.pixels[at++] = (uint8_t)(v >> 8);
            }
        }
        d.finish();
    } catch (const JpegError&) {
        img.failed = true;
    }
    return img;
}

}

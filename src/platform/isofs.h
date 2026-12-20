// a disc image read in place: iso9660 with its joliet tree, and the
// microsoft cabinets some discs carry. a zip of a game's folder opens as an image too (stored and deflate entries). nothing is loaded whole: every read goes to a Source at an offset, a
// file on the desktop, a File slice on the web later. names come out in cp1250, '/' between parts, as the
// engine's own paths are
#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace bloomoo::platform::iso {

// bytes at an offset, from wherever the image is
struct Source {
    virtual ~Source() = default;
    virtual uint64_t size() const = 0;
    // false when the range is not all there
    virtual bool readAt(uint64_t off, void* to, size_t n) = 0;
};

// a host file, opened read only. on the web a "webdisc:<id>/<name>" path is the page's File of that id (web/disc.js):
// read in place, never whole
std::unique_ptr<Source> openFile(const std::string& path, std::string& why);
// the page's disc path ("webdisc:" first); false natively
bool isWebDisc(const std::string& path);
// the page's File as a Source (isofs_web.cpp): on the main thread a slice awaited, on a worker thread a read the page's
// disc reader does for it (FileReaderSync); null natively and for an id the page has no file of
std::unique_ptr<Source> openWebDisc(const std::string& path, std::string& why);
// bytes held in memory (tests, a cab read out of an image)
std::unique_ptr<Source> memory(std::vector<uint8_t> bytes);

struct Entry {
    std::string path;  // "dane/Application.def": cp1250, no ";1", no leading '/'
    uint64_t offset = 0;  // in the image
    uint64_t size = 0;
    bool dir = false;
    // a zip's file (or a pack's of one): 8 deflate, 0 stored; packed: its bytes as they lie at offset, crc: of the file
    uint16_t method = 0;
    uint64_t packed = 0;
    uint32_t crc = 0;
    // the bytes it takes in the image
    uint64_t stored() const { return method ? packed : size; }
};

// one ucs-2 unit as cp1250, 0 where cp1250 has none
unsigned char cp1250Of(uint16_t u);

class Image {
public:
    // reads the volume descriptors and the whole tree (directories only, no file data). prefers the joliet
    // tree; a disc without one gives the primary tree's names (";1" and a lone trailing '.' cut off).
    // refuses an image that is udf only, one with a file in more than one extent, a tree that loops.
    // a pack of a disc's files (packOf, "BDP1" or "BDP2" at its start) opens the same way: its files as they were on
    // the disc. a zip ("PK" at its start) gives its files from the central directory, zip64 too: stored and deflate
    // read, an encrypted file or another method refused, a mac's __MACOSX/ left out; names in utf-8 (the flag, the
    // unicode path field, or bytes that are utf-8) as cp1250, others as they are
    bool open(std::unique_ptr<Source> src, std::string& why);

    const std::vector<Entry>& entries() const { return entries_; }
    // the entry by its path, any case (cp1250 letters too); null when there is none
    const Entry* find(const std::string& path) const;
    // n bytes at off in the file, fewer at its end; -1 when the image ends before it. a deflated file is unpacked
    // whole (its crc checked) and the last one kept for the next read
    int64_t read(const Entry& e, uint64_t off, void* to, size_t n);
    bool readAll(const Entry& e, std::vector<uint8_t>& out);

    bool zip() const { return zip_; }
    bool joliet() const { return joliet_; }
    const std::string& volumeId() const { return volumeId_; }
    // a name joliet had that cp1250 cannot write ('?' put in its place)
    int unmapped() const { return unmapped_; }
    Source& source() { return *src_; }

private:
    std::unique_ptr<Source> src_;
    std::vector<Entry> entries_;
    bool zip_ = false;
    bool joliet_ = false;
    std::mutex unpackLock_;
    uint64_t unpackedAt_ = UINT64_MAX;  // the offset of the file in unpacked_
    std::vector<uint8_t> unpacked_;
    std::string volumeId_;
    int unmapped_ = 0;
};

// a microsoft cabinet (MSCF 1.3): its files, and their bytes for stored and mszip folders. lzx, quantum, a
// cabinet split over several files and installshield's own format are refused with a reason
class Cab {
public:
    struct File {
        std::string name;  // as stored, '\' turned into '/'
        uint32_t size = 0;
        uint32_t offsetInFolder = 0;
        uint16_t folder = 0;
        uint16_t attribs = 0;
    };
    struct Folder {
        uint32_t firstData = 0;  // offset of its first CFDATA in the cabinet
        uint16_t blocks = 0;
        uint16_t compress = 0;  // low 4 bits: 0 stored, 1 mszip, 2 quantum, 3 lzx
    };

    // src is the cabinet's bytes (a file, or an entry of an image read through sub())
    bool open(std::unique_ptr<Source> src, std::string& why);
    const std::vector<File>& files() const { return files_; }
    const std::vector<Folder>& folders() const { return folders_; }
    uint16_t flags() const { return flags_; }
    // the file's bytes; every block's checksum is checked on the way
    bool extract(const File& f, std::vector<uint8_t>& out, std::string& why);
    // every block of a folder unpacked and checked, nothing kept: false and why on the first bad one
    bool verifyFolder(int folder, uint64_t& unpacked, std::string& why);

private:
    template <class Sink> bool unpack(int folder, Sink&& sink, std::string& why);
    std::unique_ptr<Source> src_;
    std::vector<File> files_;
    std::vector<Folder> folders_;
    uint16_t flags_ = 0;
    uint8_t dataReserve_ = 0;
};

// an image's entry as a Source of its own (a cab on a disc read in place); a deflated one unpacked into memory
std::unique_ptr<Source> sub(Image& img, const Entry& e);
// a zip's file names from its central directory, nothing else read; false with why when it is no zip read here
bool zipNames(Source& src, std::vector<std::string>& names, std::string& why);
// a deflated file's bytes, its size and crc checked
bool unpackEntry(Source& src, const Entry& e, std::vector<uint8_t>& out);

// some of a disc's files as one file of their own (the web keeps a disc's game files so):
// "BDP1", u32 count, then each file's u16 name length, its name (cp1250, as Entry::path),
// u64 offset in the pack, u64 size; then the files' bytes one after the other. the pack opens as an Image does.
// a zip's deflated files go in as they are packed: "BDP2", each file's fields then u64 packed size, u32 crc, u16 method
struct Pack {
    std::string header;
    struct Copy {
        uint64_t from, size, to;  // the bytes at `from` in the image go to `to` in the pack
    };
    std::vector<Copy> copies;
    uint64_t size = 0;  // the whole pack's
};
Pack packOf(const std::vector<const Entry*>& files);
// the web: these files of the page's disc kept in its storage as a pack (web/disc.js keep, isofs_web.cpp); convert: the
// disc is the whole image an earlier build kept, which goes once the pack is whole. nothing natively
// key: its folder in the page's storage (discid.h keptKey), label: its row's name (utf-8, keptLabel)
void keepOnPage(const std::string& path, const std::vector<const Entry*>& files, bool convert, const std::string& key,
                const std::string& label);

}  // namespace bloomoo::platform::iso

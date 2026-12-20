// riu's CAnimo editing functions where PIKLIB71.dll (RiU-piklib71) is not the other games' (annedit.h), read with
// rea ghidra (job server u7). unreachable in riu: AddEvent 0x10007c80's only reference is the export table
#include "formats/annedit.h"

#include "objects/behaviour.h"

namespace bloomoo::formats {

void animoAddEventRiu(AnnSaveAnimo& a, const AnnEvent& rec) {
    // the tables grow by one, the old slots move over (records, frame rows, sound rows)
    const size_t noe = a.events.size() + 1;
    if (a.sounds.size() < a.events.size()) a.sounds.resize(a.events.size());
    a.sounds.resize(noe);
    AnnEvent e;
    // the 0x43 bytes of rec (16 dwords, a word, a byte); +0x22 is rec's frame list pointer, so the lists are shared
    e.raw = rec.raw;
    if (e.raw.size() < 0x43) e.raw.resize(0x43, 0);
    e.name = rec.name;
    e.imageIndex = rec.imageIndex;
    std::vector<uintptr_t>& snd = a.sounds[noe - 1];
    snd.clear();
    const uint16_t n = annEventCount(e);
    if (n != 0) {
        // the sound row is new(+0x1bc << 2): one slot per event, the loop writes one per frame
        if (n > noe && objects::strictMode())
            objects::strictCrash("CAnimo::AddEvent 0x10007c80 (a sound row of the event count, filled per frame)");
        snd.assign(n, 0);
        e.frames.resize(n);
        for (AnnFrameRef& f : e.frames) annFillFrameInfo(f);
    }
    a.events.push_back(std::move(e));
}

}

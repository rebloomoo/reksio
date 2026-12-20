#pragma once
// CAnimo's and CFrame's editing and old save functions on the animo as the save functions read it
// (AnnSaveAnimo, AnnSaveFrame). unreachable in RiKN/RiKwA: no script method edits an animation
// and nothing calls CAnimo::Save / Save3 but the vtable; each body's only reference is its stub,
// whose only one is the export table. N and W the same with the addresses masked
#include "formats/ann.h"

namespace bloomoo::formats {

// the event record's frame count, +0x20 (u16)
uint16_t annEventCount(const AnnEvent& e);
void annSetEventCount(AnnEvent& e, uint16_t n);

// CAnimo::__fill_event_info N 0x100a9070 / W 0x100a9840
void annFillEventInfo(AnnEvent& e);
// CAnimo::__fill_frame_info N 0x100a90c0 / W 0x100a9890
void annFillFrameInfo(AnnFrameRef& f);
// CAnimo::GetLoop N 0x100a9020 / W 0x100a97f0: the start and end into out, the count returned
uint16_t animoGetLoop(const AnnSaveAnimo& a, int ev, uint32_t out[2]);
// CAnimo::AddFrame() N 0x100a9b00 / W 0x100aa2d0: empty
inline void animoAddFrame(AnnSaveAnimo&) {}
// CAnimo::AddFrame(CGraphicsObject*) N 0x100a8670 / W 0x100a8e40: the new frame
AnnSaveFrame& animoAddFrame(AnnSaveAnimo& a, AnnSaveFrame& src);
// CAnimo::RemoveFrame(int) N 0x100a89e0 / W 0x100a91b0
bool animoRemoveFrame(AnnSaveAnimo& a, int32_t index);
// CAnimo::UpdateSoundFX N 0x100a8b40 / W 0x100a9310
void animoUpdateSoundFX(AnnSaveAnimo& a, int ev, int fr, uintptr_t sound);
// CAnimo::RemoveEvent N 0x100a9790 / W 0x100a9f60
void animoRemoveEvent(AnnSaveAnimo& a, int ev);
// CAnimo::RemoveAllEvents N 0x100a9950 / W 0x100aa120
void animoRemoveAllEvents(AnnSaveAnimo& a);
// CAnimo::ExchangeFrames N 0x100a9b10 / W 0x100aa2e0
void animoExchangeFrames(AnnSaveAnimo& a, int ev, int f1, int f2);
// CAnimo::RemoveFrame(int, int) N 0x100a9bb0 / W 0x100aa380
void animoRemoveFrame(AnnSaveAnimo& a, int ev, int fr);
// CAnimo::RemoveAllFrames N 0x100a9d60 / W 0x100aa530
void animoRemoveAllFrames(AnnSaveAnimo& a, int ev);
// CAnimo::ClearWAVEntry N 0x100aaff0 / W 0x100ab7c0
void animoClearWAVEntry(AnnSaveAnimo& a, int ev, int fr);

// CAnimo::AddEvent(_annEventInfo3*) riu 0x10007c80 (annedit_riu.cpp): the count + 1, three new tables (records,
// frame rows, sound rows) of that many slots, the old slots moved, the last a 0x43 byte copy of rec. with frames
// (the copy's +0x20): a frame row of that many fresh __fill_frame_info records, and a sound row that riu sizes by
// the event count (+0x1bc << 2), not the frame count, then fills one 0 per frame: a frame count above the event
// count writes past that block (strictCrash; the guard keeps the row at the frame count). no frames: both null
void animoAddEventRiu(AnnSaveAnimo& a, const AnnEvent& rec);

// CFrame(CWindow*, CGraphicsObject*) N 0x100a72b0 / W 0x100a7a70
AnnSaveFrame frameFromObject(const AnnSaveFrame& src);
// CFrame(const CFrame&) N 0x100a7330 / W 0x100a7af0: only the window is taken
AnnSaveFrame frameFromFrame(const AnnSaveFrame& src);
// CFrame::SaveHeader3 N 0x100a78d0 / W 0x100a8090: 0x20 bytes
std::string frameSaveHeader3(AnnSaveFrame& f, int16_t compression);
// CFrame::SaveHeader N 0x100a7af0 / W 0x100a82b0
std::string frameSaveHeader(AnnSaveFrame& f, int compression);
// CFrame::SaveNew N 0x100a7c40 / W 0x100a8400
std::string frameSaveNew(const AnnSaveFrame& f);

}

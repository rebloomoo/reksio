#pragma once
// the CMElement path of a sequence (port-rikn-2): CMElementCreator::createPlayable N 0x100da5f0 / W 0x100da670 and
// CMultimediaSequenceCreator::create N 0x100dd2b0 / W 0x100dd330, read from the decompiles and listings. a sequence
// the dll plays is built by load and CTreeSequenceElements (sequence.cpp); this path builds CPlayables from CMElements
// instead and nothing calls it: unreachable in RiKN/RiKwA. its playables are a CAnimo6's CPlayable side or a
// CSequencedPlayable, which the sequence tree's nodes do not mix, so this small model holds them. riu's dll has its
// own create (sequence_riu_risp.cpp on riu-seq-lw, seqCreateRiu), which has no setName at the end
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "objects/animo.h"
#include "objects/sequence.h"
#include "script/cnv.h"

namespace bloomoo::objects {

// a CPlayable as these two see it
struct MePlayable {
    std::unique_ptr<Animo> animo;     // TYPE ANIMO: the CAnimo6 (its +0x158 the playable)
    std::unique_ptr<SeqGroup> group;  // TYPE SEQUENCE: the CSequencedPlayable
    int parents = 0;                  // +0x54, one up for each create that added it
    std::string name;                 // CPlayable::setName
    // vt 0x18 addChild: CSequencedPlayable's appends; a CAnimo6's (CPlayable::addChild) does nothing
    std::vector<MePlayable*> children;
    void addChild(MePlayable* c) {
        if (group) children.push_back(c);
    }
};

// the playables made, which the dll leaks (nothing frees them)
struct MeBuilt {
    std::vector<std::unique_ptr<MePlayable>> all;
};

// createPlayable(window, element): TYPE (getPropertyValue) "ANIMO" with a FILENAME of a length above 0: a new CAnimo6
// (0x258) of the name (Animo::fromFile) and its playable's vt 0x9c setVisibility(getPropertyBoolValue("VISIBLE"));
// "SEQUENCE": a new CSequencedPlayable(window, element) (SeqGroup); anything else, or ANIMO without a name: null.
// operator== on TYPE as written
MePlayable* meCreatePlayable(Container* window, const script::CnvElement& e, MeBuilt& out);

// create(window, name, elements): the CMElement of the name (CMElements::get); none: null. else createPlayable; null:
// null. else for each child of the element (getChildren +0x24) its name created the same way from the same elements,
// a made one gets +0x54 + 1 and goes to the playable's vt 0x18; then setName(the name); the playable
MePlayable* meCreate(Container* window, const std::string& name,
                     const std::function<const script::CnvElement*(const std::string&)>& elements, MeBuilt& out);

}  // namespace bloomoo::objects

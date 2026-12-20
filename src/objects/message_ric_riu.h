#pragma once
// CMessage of ric (RiC-Patched/PIKLIB8.dll) and riu (PIKLIB71: the ctor
// 0x1007fca0 .. operator= 0x1007fd50 are the same but for the CXObject byte +4 riu leaves)
#include <deque>

#include "objects/behaviour.h"

namespace bloomoo::objects {

// CMessage of ric (vtable 0x1010f2c4, a CXObject): sender +0x10, receiver +0x14, code +0x18, parameters +0x1c /
// +0x20, notify +0x24, result +0x28. unreachable in ric: the ctor 0x100bb750, the copy ctor 0x100bb810 and operator=
// 0x100bb870 have no reference but the export table (0x10121bb4, 0x10121bb0, 0x1012234c) and neither the exe nor
// World.dll imports them, so no CMessage is ever made (CXObject::processMessage / notifyMessageReceive, which the
// exe and World.dll import, are never handed one). the getters are ICF bodies shared with other classes, which is
// why the census found them reached
struct MessageRic {
    // CMessage(sender, receiver, code, p1, p2, notify) 0x100bb750: the CXObject bytes +4 / +8 / +0xc 0, result 0
    MessageRic(void* sender, void* receiver, int code, int p1, int p2, bool notify)
        : sender(sender), receiver(receiver), code(code), p1(p1), p2(p2), notifyFlag(notify) {}
    void* getSender() const { return sender; }      // 0x100bb380: +0x10
    void* getReceiver() const { return receiver; }  // 0x100bb7a0: +0x14
    int getCode() const { return code; }            // 0x100bb7b0: +0x18
    int getParameter1() const { return p1; }        // 0x100bb7c0: +0x1c
    int getParameter2() const { return p2; }        // 0x100bb7d0: +0x20
    bool notify() const { return notifyFlag; }      // 0x100bb7e0: +0x24
    void setResult(int r) { result = r; }           // 0x100bb7f0: +0x28
    int getResult() const { return result; }        // 0x100bb800
    // ~CMessage 0x100903b0: CXObject's (nothing owned); the copy ctor / operator= copy every member (the default)
    void* sender;
    void* receiver;
    int code, p1, p2;
    bool notifyFlag;
    int result = 0;
};

// the two CXObject slots CWindow::processMessages calls: vt 0x24 processMessage (0x100c10c0: XOR EAX,EAX; RET 4, an
// ICF body) and vt 0x20 notifyMessageReceive (0x100c10b0: RET 4). a sender / receiver of a MessageRic is one of these
struct MessageTargetRic {
    virtual ~MessageTargetRic() = default;
    virtual int processMessage(MessageRic*) { return 0; }
    virtual void notifyMessageReceive(MessageRic*) {}
};

// the window's message queue (port-ric-2): the CFifoQuene the CWindow ctor makes at +0x90 and its two users.
// unreachable in ric: postMessage 0x100e2090 and processMessages 0x100e20b0 have no reference but the export table
// (0x10124bb8, 0x10124c9c) and neither the exe nor World.dll imports them
class MessageQueueRic {
public:
    // CWindow::postMessage 0x100e2090: +0x90's vt 0x5c (the fifo's push), the message as it is
    void postMessage(MessageRic* m) { q_.push_back(m); }
    // CWindow::processMessages 0x100e20b0: while +0x90's vt 0x60 (the fifo's pop, null when empty) gives one: the
    // receiver's (0x100bb7a0) vt 0x24 with the message, its answer through setResult 0x100bb7f0; notify 0x100bb7e0
    // set: the sender's (0x100bb380) vt 0x20 with it; then the message deleted (vt 0 (1)). a null receiver or sender
    // is a vt call through null: strict stops, the guard skips the call
    void processMessages() {
        while (!q_.empty()) {
            MessageRic* m = q_.front();
            q_.pop_front();
            auto* r = static_cast<MessageTargetRic*>(m->getReceiver());
            if (!r) {
                if (strictMode()) strictCrash("CWindow::processMessages 0x100e20b0 (vt 0x24 of a null receiver)");
            } else {
                m->setResult(r->processMessage(m));
            }
            if (m->notify()) {
                auto* s = static_cast<MessageTargetRic*>(m->getSender());
                if (!s) {
                    if (strictMode()) strictCrash("CWindow::processMessages 0x100e20b0 (vt 0x20 of a null sender)");
                } else {
                    s->notifyMessageReceive(m);
                }
            }
            delete m;
        }
    }
    size_t size() const { return q_.size(); }

private:
    std::deque<MessageRic*> q_;
};

}

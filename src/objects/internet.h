#pragma once
// INTERNET: CMC_Internet + CInternet, an http download into a file on a worker thread
// (CMC_Internet_Runner: GET, EXTRACT, GETPROGRESS)
#include "objects/object.h"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <thread>

namespace bloomoo::objects {

// CDownloadListener: vt 0 onDownloadFinish N 0x10017f60, vt 4 onError N 0x10017f70, both empty;
// its ctor N 0x10017f90 / W 0x100182e0 writes the vtable alone (no members). unreachable in
// RiKN/RiKwA: the ctor's only reference is its stub, whose only one is the export table
struct DownloadListener {
    virtual ~DownloadListener() = default;
    virtual void onDownloadFinish() {}
    virtual void onError(const std::string&) {}
};

class Internet : public Object {
public:
    // ctor 0x1000728e: SERVER (or the VARSERVER variable), "http://" put in front
    Internet(Container* c, const script::CnvElement* e);
    ~Internet() override;

    // getBehavioursList 0x1000283d
    std::vector<std::string> signalNames() const override {
        return {"ONINIT", "ONDONE", "ONSIGNAL", "ONCONNECTED", "ONDOWNLOADED", "ONERROR"};
    }
    Value call(script::Ctx& ctx, const std::string& method, script::Args& args) override;

    // CInternet::GET 0x10006f41: url and target file
    void get(const std::string& url, const std::string& file);
    // flushDownloadFinished 0x10006609 (vtable 0xa0), called by CMC_Scene::domodal for the
    // INTERNET objects of the scene: ONERROR when a message is waiting, else ONDOWNLOADED
    void flushDownloadFinished();
    // what the CDownloadListener side of the object saw (+0x50, +0x54)
    bool finished();
    std::string message();

    std::string server;            // the SERVER property after the prefix (unused by GET)
    std::atomic<int32_t> dataBytes{0};  // CInternet+0x1c
    std::atomic<int32_t> totalSize{0};  // CInternet+0x20
    bool session = false;          // CInternet+0 (InternetOpenA)
    std::string filename;          // CInternet+0xc
    intptr_t sessionHandle = 0;    // CInternet+4, 0 from both ctors (N 0x100e4d40, 0x100e4e00)
    bool success = false;          // CInternet+0x29: onError 0, onDownloadFinish 1

    // the dll's export-only CInternet accessors (the port folds the CInternet into this object):
    // registerListener N 0x10017ff0 / W 0x10018340 (+0x2c's vt 0x2c add) and removeListener N
    // 0x10018000 / W 0x10018350 (vt 0x40 remove): the listeners onError / onDownloadFinish tell
    // after the object itself (CMC_Internet's ctor N 0x10068cc0 adds its own +0x48 first);
    // isConnected N 0x10018010 / W 0x10018360 (+0 != 0), get / setSessionHandle N 0x10018020 /
    // 0x10018030 (+4), getDataBytes N 0x10018050 (+0x1c), setTotalSize / getTotalSize N 0x10018060
    // / 0x10018070 (+0x20), isSuccess N 0x10018080 (+0x29), stopDownload N 0x100180c0 (+0x28 = 0),
    // doDownload N 0x100180d0 (+0x28), onDownload N 0x10018040 (+0x1c += n; the worker adds
    // inline); CMC_Internet::getInternetIfc N 0x1001f850 / W 0x1001fba0 (+0x4c, the CInternet:
    // this object). W the same masked. unreachable in RiKN/RiKwA: each body's only reference is its
    // stub, whose only one is the export table
    void registerListener(DownloadListener* l);
    void removeListener(DownloadListener* l);
    bool isConnected() const { return session; }
    intptr_t getSessionHandle() const { return sessionHandle; }
    void setSessionHandle(intptr_t h) { sessionHandle = h; }
    void onDownload(int32_t n) { dataBytes += n; }
    int32_t getDataBytes() const { return dataBytes; }
    void setTotalSize(int32_t n) { totalSize = n; }
    int32_t getTotalSize() const { return totalSize; }
    bool isSuccess() const { return success; }
    void stopDownload() { doDownload_ = false; }
    bool doDownload() const { return doDownload_; }
    Internet* getInternetIfc() { return this; }

    // CInternet+0x24 (the thread handle GET tests): set by GET, 0 from onError, onDownloadFinish
    // and the thread's end
    std::atomic<bool> running_{false};
    // CInternet::onError N 0x100e4f90 / W 0x100e5010 and onDownloadFinish N 0x100e5050 / W
    // 0x100e50d0 (CMC_Internet::onError 0x10004f75 / onDownloadFinish 0x1000508d after them)
    void onError(const std::string& msg);
    void onFinish();

private:
    void worker(int fd, std::string rest);
    void dropFd(int fd);
    std::mutex lock_;
    bool flag_ = false;
    std::string message_;
    std::thread thread_;
    // the threads a GET started while an earlier one still ran (onError and onDownloadFinish clear
    // +0x24, so a later GET starts another), and the sockets of every running worker
    std::vector<std::thread> older_;
    std::vector<int> openFds_;
    std::atomic<int> fd_{-1};
    std::atomic<bool> doDownload_{true};  // CInternet+0x28
    std::vector<DownloadListener*> listeners_;  // CInternet+0x2c after the object's own
};

}

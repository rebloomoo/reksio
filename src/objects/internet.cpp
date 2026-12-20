#include "objects/internet.h"

#include "engine/paths.h"
#include "gfx/wrap32.h"
#include "objects/behaviour.h"
#include "objects/container.h"
#include "objects/netio.h"
#include "objects/selfextract.h"
#include "platform/vfs.h"
#include "script/cnv.h"
#include "script/xstring.h"

#include <algorithm>
#include <cstring>

namespace bloomoo::objects {

namespace {
// the messages CInternet hands its listeners (cp1250 bytes as in the dll)
const char* const kNoConnection = "Brak po\xb3\xb9" "czenia z internetem";  // 0x1019d528
const char* const kOpenUrl = "B\xb3\xb9" "d podczas otwierania URL";          // 0x1019d504
const char* const kThread = "Error while creating worker thread.";
const char* const kReadData = "Blad podczas wczytywania danych.";
const char* const kNoFile = "Nie moge utworzyc pliku.";
const char* const kStopped = "Wczytywanie pliku zostalo przerwane.";

std::string replaceAll(std::string s, const std::string& from, const std::string& to) {
    if (from.empty()) return s;
    size_t p = 0;
    while ((p = s.find(from, p)) != std::string::npos) {
        s.replace(p, from.size(), to);
        p += to.size();
    }
    return s;
}

// InternetOpenUrlA for http: connect, send the request, read the status and headers
int openUrl(const std::string& url, std::string& rest, int32_t& contentLength) {
    if (!script::startsWith(script::lower(url), "http://")) return -1;
    std::string hp = url.substr(7);
    size_t slash = hp.find('/');
    std::string path = slash == std::string::npos ? "/" : hp.substr(slash);
    std::string host = slash == std::string::npos ? hp : hp.substr(0, slash);
    int port = 80;
    if (size_t c = host.find(':'); c != std::string::npos) {
        port = script::toNumber(host.substr(c + 1));
        host = host.substr(0, c);
    }
    int fd = netio::connectTcp(host, port);
    if (fd < 0) return -1;
    std::string req = "GET " + path + " HTTP/1.0\r\nHost: " + host + "\r\nUser-Agent: BlooMoo-agent-1\r\n" +
                      "Pragma: no-cache\r\nConnection: close\r\n\r\n";
    if (!netio::sendAll(fd, req)) {
        netio::closeSocket(fd);
        return -1;
    }
    std::string head;
    char buf[1024];
    size_t end;
    while ((end = head.find("\r\n\r\n")) == std::string::npos) {
        long n = netio::readBlocking(fd, buf, sizeof buf);
        if (n <= 0) {
            netio::closeSocket(fd);
            return -1;
        }
        head.append(buf, (size_t)n);
    }
    rest = head.substr(end + 4);
    head.resize(end);
    contentLength = 0;
    // HttpQueryInfo(HTTP_QUERY_CONTENT_LENGTH) -> toLong, nothing without the header
    std::string low = script::lower(head);
    if (size_t p = low.find("\r\ncontent-length:"); p != std::string::npos) {
        size_t from = p + 17, to = head.find("\r\n", from);
        contentLength = script::toNumber(script::allTrim(head.substr(from, to == std::string::npos ? std::string::npos : to - from)));
    }
    return fd;
}
}

Internet::Internet(Container* c, const script::CnvElement* e) : Object(c, e ? e->name : "temp", TInternet) {
    if (e) server = e->get("SERVER");
    if (server.empty() && c)
        if (Object* v = c->getObject("VARSERVER")) server = v->toString();  // its vt 0x1c
    if (!script::startsWith(server, "http://")) server = "http://" + server;
    // CInternet::init 0x10006cd5: InternetAttemptConnect, InternetOpenA("BlooMoo-agent-1").
    // the web build has no sockets: no session, as on a machine without a connection
#ifdef __EMSCRIPTEN__
    session = false;
#else
    session = true;
#endif
    if (e) initHandlers(c, e);
}

Internet::~Internet() {
    doDownload_ = false;
    {
        std::lock_guard<std::mutex> g(lock_);
        for (int fd : openFds_) netio::shutdownSocket(fd);
    }
    if (thread_.joinable()) thread_.join();
    for (std::thread& t : older_)
        if (t.joinable()) t.join();
}

// CInternet::onError N 0x100e4f90: +0x24 0, +0x29 0, then every listener's vt 4 with the text;
// onDownloadFinish N 0x100e5050: +0x24 0, +0x29 1, every listener's vt 0. +0x24 is the thread
// handle GET tests, so after any error (GET's own "Error while creating worker thread." among
// them) the next GET starts a thread even while one still runs
void Internet::onError(const std::string& msg) {
    std::vector<DownloadListener*> ls;
    {
        std::lock_guard<std::mutex> g(lock_);
        running_ = false;
        success = false;
        message_ = msg;
        flag_ = true;
        ls = listeners_;
    }
    for (DownloadListener* l : ls) l->onError(msg);
}

void Internet::onFinish() {
    std::vector<DownloadListener*> ls;
    {
        std::lock_guard<std::mutex> g(lock_);
        running_ = false;
        success = true;
        flag_ = true;
        ls = listeners_;
    }
    for (DownloadListener* l : ls) l->onDownloadFinish();
}

void Internet::registerListener(DownloadListener* l) {
    std::lock_guard<std::mutex> g(lock_);
    listeners_.push_back(l);
}

// CXVector::remove: the first entry of that pointer
void Internet::removeListener(DownloadListener* l) {
    std::lock_guard<std::mutex> g(lock_);
    for (size_t i = 0; i < listeners_.size(); i++)
        if (listeners_[i] == l) {
            listeners_.erase(listeners_.begin() + (long)i);
            return;
        }
}

bool Internet::finished() {
    std::lock_guard<std::mutex> g(lock_);
    return flag_;
}

std::string Internet::message() {
    std::lock_guard<std::mutex> g(lock_);
    return message_;
}

void Internet::get(const std::string& url, const std::string& file) {
    filename = file;
    if (!session) {
        onError(kNoConnection);
        return;
    }
    std::string rest;
    int32_t len = 0;
    int fd = openUrl(url, rest, len);
    if (fd < 0) onError(kOpenUrl);
    if (fd < 0 || running_) {
        // a failed open, or a download still running, ends here
        onError(kThread);
        if (fd >= 0) netio::closeSocket(fd);
        return;
    }
    // the previous worker may still run: it goes on beside the new one
    if (thread_.joinable()) older_.push_back(std::move(thread_));
    totalSize = len;
    running_ = true;
    fd_ = fd;
    {
        std::lock_guard<std::mutex> g(lock_);
        openFds_.push_back(fd);
    }
    thread_ = std::thread([this, fd, rest] { worker(fd, rest); });
}

void Internet::dropFd(int fd) {
    std::lock_guard<std::mutex> g(lock_);
    openFds_.erase(std::remove(openFds_.begin(), openFds_.end(), fd), openFds_.end());
}

// the thread 0x100067d0 -> 0x100e5310: content length (0x100e4c00, always true), then the
// copy into the file (0x100e5090)
void Internet::worker(int fd, std::string data) {
    const int fd_start = fd;
    std::string path = engine::resolveFile(filename, "");
    bool ok = true;
    // an empty file name: the thread ends, no signal, the handle stays open
    if (!filename.empty()) {
        // CFile(window, name, mode): no handle is "Nie moge..." and returns false, which the
        // thread turns into "Blad..."
        if (!platform::vfs().write(path, "")) {
            onError(kNoFile);
            ok = false;
        } else {
            // InternetQueryDataAvailable / InternetReadFile until nothing comes; each block
            // written and counted (CInternet::onDownload 0x10007095), the stop flag looked
            // at after it
            std::string body;
            char buf[4096];
            for (;;) {
                long n;
                if (!data.empty()) {
                    n = (long)std::min(data.size(), sizeof buf);
                    std::memcpy(buf, data.data(), (size_t)n);
                    data.erase(0, (size_t)n);
                } else {
                    n = netio::readBlocking(fd, buf, sizeof buf);
                }
                if (n <= 0) break;
                body.append(buf, (size_t)n);
                dataBytes += (int32_t)n;
                if (!doDownload_) break;
            }
            platform::vfs().write(path, body);
            dropFd(fd_start);
            netio::closeSocket(fd);
            fd = -1;
            if (doDownload_) onFinish();
            else onError(kStopped);
        }
    }
    if (!ok) onError(kReadData);
    if (fd >= 0) dropFd(fd_start);
    netio::closeSocket(fd);
    running_ = false;
}

void Internet::flushDownloadFinished() {
    std::string msg;
    {
        std::lock_guard<std::mutex> g(lock_);
        if (!flag_) return;
        msg = message_;
        flag_ = false;
        if (!msg.empty()) message_.clear();
    }
    onSignal(msg.empty() ? "ONDOWNLOADED" : "ONERROR");
}

// CMC_Internet_Runner::run 0x1000531c
Value Internet::call(script::Ctx& ctx, const std::string& m, script::Args& a) {
    if (m == "GET") {
        // get 0x10004a43: url "http://" + the first argument, file the second ("" without
        // it); "&equals" and "&slash" in both turn back into '=' and '/'
        if (a.empty()) {
            if (strictMode()) strictCrash("CMC_Internet_Runner::get 0x100691d0");
            return {};
        }
        std::string url = "http://" + a[0].toStr(), file = a.size() > 1 ? a[1].toStr() : "";
        for (std::string* s : {&file, &url}) {
            *s = replaceAll(*s, "&equals", "=");
            *s = replaceAll(*s, "&slash", "/");
        }
        get(url, file);
        return {};
    }
    if (m == "GETPROGRESS") {
        // getProgress 0x100048cc: bytes * 100 / total, 0 without a total. imul by 100 then cdq, idiv: the
        // product wraps at 32 bits (0x1006971a)
        const int32_t t = totalSize;
        return Value::ofInt(t > 0 ? wrap32::mul32(dataBytes, 100) / t : 0);
    }
    if (m == "EXTRACT") {
        // extract 0x10006b59: CSelfExtract("temp\\" + first); ReadTOC, then ExtractFiles into
        // the second
        if (a.size() < 2) {
            if (strictMode()) strictCrash("CMC_Internet_Runner::extract 0x100695b0");
            return {};
        }
        SelfExtract x("temp\\" + a[0].toStr());
        if (x.readTOC()) x.extractFiles(a[1].toStr());
        return {};
    }
    return Object::call(ctx, m, a);
}

}

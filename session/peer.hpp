#pragma once
#include "frames.hpp"
#include <memory>

namespace p22::net {
// Test harness only. FDs must already be connected to a distinct kernel-assigned
// localhost port. A fresh pipe-delivered key is used for each peer pair.
class LocalPeer {
    struct Impl;
    std::unique_ptr<Impl> link_;
public:
    int sent=0,opened=0,dropped=0,retried=0,rejected=0;
    LocalPeer(int fd,int role);
    ~LocalPeer();
    Bytes exchange(uint32_t seq,const Bytes& outgoing,bool final=false);
};
}

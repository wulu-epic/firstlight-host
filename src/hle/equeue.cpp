#include "hle/equeue.h"

#include <chrono>
#include <functional>
#include <memory>

#include "hle/kernel_errors.h"

namespace fl::hle {
namespace {

std::mutex g_tableM;
std::map<uint64_t, std::unique_ptr<Equeue>> g_table;
uint64_t g_nextHandle = 1;

}  // namespace

uint32_t Equeue::AddUserEvent(int id, bool edge) {
    std::lock_guard<std::mutex> lk(m_);
    for (const auto& u : users_) {
        if (u.id == id) return kErrorEinval;
    }
    users_.push_back(UserEvent{id, edge, false, nullptr});
    return 0;
}

uint32_t Equeue::DeleteUserEvent(int id) {
    std::lock_guard<std::mutex> lk(m_);
    for (auto it = users_.begin(); it != users_.end(); ++it) {
        if (it->id == id) {
            users_.erase(it);
            return 0;
        }
    }
    return kErrorEinval;
}

uint32_t Equeue::TriggerUserEvent(int id, void* udata) {
    {
        std::lock_guard<std::mutex> lk(m_);
        bool found = false;
        for (auto& u : users_) {
            if (u.id == id) {
                u.triggered = true;
                u.udata = udata;
                found = true;
            }
        }
        if (!found) return kErrorEinval;
    }
    cv_.notify_all();
    return 0;
}

uint32_t Equeue::Wait(GuestEvent* out, int32_t maxOut, int32_t* numOut,
                      const uint32_t* timeoutUs) {
    if (out == nullptr || numOut == nullptr || maxOut <= 0) return kErrorEinval;
    std::unique_lock<std::mutex> lk(m_);
    const auto anyReady = [&] {
        for (const auto& u : users_) {
            if (u.triggered) return true;
        }
        return false;
    };
    if (timeoutUs == nullptr) {
        cv_.wait(lk, anyReady);
    } else {
        const auto deadline = std::chrono::steady_clock::now() +
                              std::chrono::microseconds(*timeoutUs);
        if (!cv_.wait_until(lk, deadline, anyReady)) {
            *numOut = 0;
            return kErrorEtimedout;
        }
    }
    int32_t n = 0;
    for (auto& u : users_) {
        if (n >= maxOut) break;
        if (!u.triggered) continue;
        out[n].ident = static_cast<uint64_t>(u.id);
        out[n].filter = kEvfiltUser;
        out[n].flags = 0;
        out[n].fflags = 0;
        out[n].data = 0;
        out[n].udata = u.udata;
        if (u.edge) u.triggered = false;  // edge: consumed on report
        ++n;
    }
    *numOut = n;
    return 0;
}

size_t Equeue::UserEventCount() const {
    std::lock_guard<std::mutex> lk(m_);
    return users_.size();
}

uint64_t EqueueCreate(Equeue** out) {
    std::lock_guard<std::mutex> lk(g_tableM);
    const uint64_t h = g_nextHandle++;
    g_table[h] = std::make_unique<Equeue>();
    *out = g_table[h].get();
    return h;
}

Equeue* EqueueLookup(uint64_t handle) {
    std::lock_guard<std::mutex> lk(g_tableM);
    auto it = g_table.find(handle);
    return it == g_table.end() ? nullptr : it->second.get();
}

bool EqueueDestroy(uint64_t handle) {
    std::lock_guard<std::mutex> lk(g_tableM);
    return g_table.erase(handle) != 0;
}

}  // namespace fl::hle

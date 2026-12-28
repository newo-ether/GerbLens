#ifndef LOADCANCEL_H
#define LOADCANCEL_H

#include <atomic>
#include <stdexcept>

namespace GerbLens {
// Only the loading worker installs a flag. Synchronous importers remain independent of Qt.
class LoadScope {
public:
    explicit LoadScope(const std::atomic_bool &flag): previous(current) {
        current = &flag;
    }
    ~LoadScope() {
        current = previous;
    }
    static void checkpoint() {
        if (current && current->load(std::memory_order_relaxed)) {
            throw std::runtime_error("Load cancelled.");
        }
    }
private:
    inline static thread_local const std::atomic_bool *current = nullptr;
    const std::atomic_bool *previous;
};
} // namespace GerbLens
#endif

#include "sgl/Events.hpp"

#include "backend/Backend.hpp"
#include "common/Internal.hpp"

namespace sgl {
namespace {

detail::Backend* RequireBackend() {
    auto* backend = detail::GetBackend();
    if (!backend) {
        ReportError(ErrorCode::NotInitialized, "sgl ist nicht initialisiert.");
    }
    return backend;
}

} // namespace

void PollEvents() {
    if (auto* backend = RequireBackend()) {
        detail::BeginInputFrame();
        backend->pollEvents();
        detail::EndInputFrame();
    }
}

void WaitEvents() {
    if (auto* backend = RequireBackend()) {
        detail::BeginInputFrame();
        backend->waitEvents(-1.0);
        detail::EndInputFrame();
    }
}

void WaitEventsTimeout(f64 seconds) {
    if (auto* backend = RequireBackend()) {
        detail::BeginInputFrame();
        backend->waitEvents(seconds);
        detail::EndInputFrame();
    }
}

void PostEmptyEvent() {
    if (auto* backend = RequireBackend()) {
        backend->postEmptyEvent();
    }
}

} // namespace sgl

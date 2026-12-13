#include <coroutine>

import loia.coroutine;

// The frame is owned by the module-only TU.
std::coroutine_handle<> resume_from_header(loia::CoroutineHandle<> handle) {
    handle.resume();
    return std::coroutine_handle<>::from_address(handle.address());
}

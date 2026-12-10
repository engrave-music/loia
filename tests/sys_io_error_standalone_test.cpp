// Verifies @loia//:sys_io_error links standalone (without @loia//:sys) and
// resolves loia::io_error_from_os cleanly under -nostdinc -nostdinc++.

import loia.core;
import loia.text;
import loia.sys.io_error;

int main() {
    const loia::IoError err = loia::io_error_from_os(2, "standalone_probe");
    if (err.os_error != 2) return 1;
    if (err.message.empty()) return 2;
    if (loia::io_error_code_name(loia::IoErrorCode::NotFound) != "not_found") return 3;
    return 0;
}

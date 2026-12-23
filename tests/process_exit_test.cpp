import loia.sys;

namespace {

struct StackGuard {
    ~StackGuard() { __builtin_trap(); }
};

} // namespace

int main() {
    StackGuard guard;
    // Normal process exit must skip automatic destructors.
    loia::process::exit(0);
}

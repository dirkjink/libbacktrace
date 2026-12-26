// A conventional, dynamically loaded ELF shared library.
extern "C" [[gnu::noinline]] void trail_module(void (*callback)()) {
    callback();
}

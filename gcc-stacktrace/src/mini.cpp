// Only the public trampoline is visible in .dynsym.
// The marker name in .symtab is the one the test asks for.
extern "C" [[gnu::noinline, gnu::visibility("hidden")]]
void trail_hidden(void (*callback)()) {
    callback();
}

extern "C" [[gnu::noinline]] void trail_module(void (*callback)()) {
    trail_hidden(callback);
}

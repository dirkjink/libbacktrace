#include <dlfcn.h>
#include <stacktrace>
#include <iostream>
#include <cstring>
#include <cstdlib>

#if !defined(__cpp_lib_stacktrace) || __cpp_lib_stacktrace < 202011L
#error "libstdc++ without std::stacktrace"
#endif

// Only public C++23 queries. A marker calls us directly in both the program and the DSO.
[[gnu::noinline]] void observe() {
    const auto t = std::stacktrace::current();
    if (t.size() < 2) {
        std::cerr << "no caller frame\n";
        std::exit(2);
    }
    const auto& f = t[1];
    std::cout << f.description() << '\t' << f.source_file() << '\t'
              << f.source_line() << '\n';
}

extern "C" [[gnu::noinline]] void trail_marker() {
    observe();
}

int main(int argc, char** argv) {
    if (argc < 2) {
        trail_marker();
        return 0;
    }
    if (std::strcmp(argv[1], "after") == 0) trail_marker();
    if (std::strcmp(argv[1], "capture") == 0 ||
        std::strcmp(argv[1], "name") == 0 ||
        std::strcmp(argv[1], "file") == 0 ||
        std::strcmp(argv[1], "line") == 0) {
        const auto snapshot = std::stacktrace::current();
        if (snapshot.empty()) return 5;
        if (std::strcmp(argv[1], "name") == 0 && snapshot[0].description().empty()) return 6;
        if (std::strcmp(argv[1], "file") == 0 && snapshot[0].source_file().empty()) return 7;
        if (std::strcmp(argv[1], "line") == 0 && snapshot[0].source_line() == 0) return 8;
    }
    void* m = dlopen("./module.so", RTLD_NOW | RTLD_LOCAL);
    if (!m) {
        std::cerr << dlerror() << '\n';
        return 3;
    }
    using Fn = void (*)(void (*)());
    auto entry = reinterpret_cast<Fn>(dlsym(m, "trail_module"));
    if (!entry) {
        std::cerr << dlerror() << '\n';
        return 4;
    }
    entry(observe);
    dlclose(m);
}

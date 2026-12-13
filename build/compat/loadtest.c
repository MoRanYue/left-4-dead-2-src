#include <windows.h>
#include <stdio.h>
int main(int argc, char** argv) {
    int i, fail = 0;
    for (i = 1; i < argc; i++) {
        HMODULE h = LoadLibraryA(argv[i]);
        if (!h) { printf("%-26s LOAD FAIL err=%lu\n", argv[i], GetLastError()); fail++; }
        else {
            void* ci = (void*)GetProcAddress(h, "CreateInterface");
            printf("%-26s OK  CreateInterface=%s\n", argv[i], ci ? "yes" : "no");
        }
    }
    return fail;
}

#include <windows.h>
#include <stdio.h>
typedef void* (__cdecl *CreateInterfaceFn)(const char* name, int* returnCode);
int main(int argc, char** argv) {
    HMODULE h = LoadLibraryA(argv[1]);
    if (!h) { printf("load fail err=%lu\n", GetLastError()); return 1; }
    CreateInterfaceFn f = (CreateInterfaceFn)GetProcAddress(h, "CreateInterface");
    if (!f) { printf("no CreateInterface\n"); return 2; }
    for (int i = 2; i < argc; i++) {
        int rc = 0;
        void* p = f(argv[i], &rc);
        printf("%-24s ptr=0x%08X rc=%d\n", argv[i], (unsigned)(size_t)p, rc);
    }
    return 0;
}

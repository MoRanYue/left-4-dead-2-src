// Compatibility shim for prebuilt VC6/VC10 static libraries that still reference the
// removed `__iob_func` CRT helper (jpeglib.lib, bzip2.lib, ...).
//
// Old code computes `&__iob_func()[i]`, i.e. it adds i * sizeof_the_old_FILE, and in
// VC6/VC10 that FILE was a 32-byte struct on x86. The UCRT replaced it with opaque
// per-stream objects, so no 3-element array of FILE structs exists any more.
//
// All the bundled libraries only use this to reach `stderr` (index 2) on error paths,
// so return a base that makes index 2 line up with the real UCRT stream.
#include <stdio.h>

extern "C" FILE* __cdecl __acrt_iob_func(unsigned int index);

extern "C" FILE* __cdecl __iob_func(void)
{
    // stderr (index 2) must land on the real UCRT stream.
    enum { OLD_FILE_SIZE = 32 };
    return reinterpret_cast<FILE*>(
        reinterpret_cast<char*>(__acrt_iob_func(2)) - 2 * OLD_FILE_SIZE);
}

// Link-only stub for the absent thirdparty/telemetry SDK (leak ships headers only).
// Signatures need only match the stdcall arg-byte counts: @0, @0, @12, @20.
extern "C" {
void __stdcall tmStartup(void) {}
void __stdcall tmShutdown(void) {}
void __stdcall tmInitializeContext(void* a, int b, void* c) { (void)a; (void)b; (void)c; }
void __stdcall tmLoadTelemetryEx(void* a, void* b, void* c, int d, int e) { (void)a; (void)b; (void)c; (void)d; (void)e; }
}

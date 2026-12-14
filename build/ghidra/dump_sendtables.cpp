// dump_sendtables.cpp - dump Source-engine SendTable/RecvTable structures from a live process.
// Usage: dump_sendtables.exe <pid> <module-substring> <out.json>
//
// Assumes 2013-era layout (verified against self-built server.dll + source):
//   SendTable: +0 SendProp* m_pProps; +4 int m_nProps; +8 const char* m_pNetTableName;
//              +12 CSendTablePrecalc* m_pPrecalc; +16 bitfields
//   SendProp (stride 84): +0 vptr; +4 m_pMatchingRecvProp; +8 SendPropType m_Type;
//              +12 int m_nBits; +16 float m_fLowValue; +20 float m_fHighValue;
//              +24 m_pArrayProp; +28 m_ArrayLengthProxy; +32 m_nElements;
//              +36 m_ElementStride; +40 m_pExcludeDTName; +44 m_pParentArrayPropName;
//              +48 m_pVarName; +52 m_fHighLowMul; +56 byte m_priority; +60 m_Flags;
//              +64 m_ProxyFn; +68 m_DataTableProxyFn; +72 m_pDataTable;
//              +76 m_Offset; +80 m_pExtraData
#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <string>
#include <vector>
#include <map>
#include <algorithm>
#include <functional>

static HANDLE g_h = NULL;
static std::vector<uint8_t> g_img;
static uint32_t g_base = 0, g_size = 0;

static inline uint32_t D(uint32_t off) {
    if (off + 4 > g_size) return 0;
    uint32_t v; memcpy(&v, &g_img[off], 4); return v;
}
static inline float F(uint32_t off) {
    if (off + 4 > g_size) return 0.f;
    float v; memcpy(&v, &g_img[off], 4); return v;
}
static inline bool InMod(uint32_t a) { return a >= g_base && a < g_base + g_size; }
static inline uint32_t Off(uint32_t a) { return a - g_base; }

static bool ReadStr(uint32_t addr, std::string& out, int cap = 160) {
    if (!InMod(addr)) return false;
    uint32_t o = Off(addr);
    out.clear();
    for (int i = 0; i < cap; i++) {
        if (o + i >= g_size) return false;
        char c = (char)g_img[o + i];
        if (c == 0) return !out.empty();
        unsigned char u = (unsigned char)c;
        if (u < 0x20 || u > 0x7e) return false;
        out.push_back(c);
    }
    return false;
}

// JSON string escaping (names can contain quotes, e.g. the array prop "player_array").
static std::string Esc(const std::string& s) {
    std::string o;
    o.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"':  o += "\\\""; break;
            case '\\': o += "\\\\"; break;
            case '\b': o += "\\b"; break;
            case '\f': o += "\\f"; break;
            case '\n': o += "\\n"; break;
            case '\r': o += "\\r"; break;
            case '\t': o += "\\t"; break;
            default:
                if (c < 0x20) { char buf[8]; sprintf_s(buf, "\\u%04x", c); o += buf; }
                else o += (char)c;
        }
    }
    return o;
}

struct Prop {
    std::string name;
    uint32_t type = 0, bits = 0, flags = 0, elements = 1, offset = 0;
    float low = 0, high = 0;
    uint32_t nestedAddr = 0, proxyAddr = 0;
    std::string nested;
};

struct Table {
    uint32_t addr = 0;
    std::string name;
    std::vector<Prop> props;
    uint32_t propsAddr = 0, nProps = 0;
};

static const int PROP_STRIDE = 84;

// Validate a props array; returns number of valid consecutive props.
static int ValidateProps(uint32_t propsAddr, uint32_t nProps, std::vector<Prop>* out) {
    int valid = 0;
    uint32_t n = nProps > 4096 ? 4096 : nProps;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t p = propsAddr + i * PROP_STRIDE;
        if (!InMod(p) || Off(p) + PROP_STRIDE > g_size) break;
        uint32_t type = D(Off(p) + 8);
        uint32_t bits = D(Off(p) + 12);
        uint32_t namePtr = D(Off(p) + 48);
        std::string nm;
        if (type > 7 || bits > 64 || !ReadStr(namePtr, nm) || nm.size() > 96) break;
        valid++;
        if (out) {
            Prop pr;
            pr.name = nm;
            pr.type = type; pr.bits = bits;
            pr.flags = D(Off(p) + 60);
            pr.elements = D(Off(p) + 32);
            pr.offset = D(Off(p) + 76);
            pr.low = F(Off(p) + 16);
            pr.high = F(Off(p) + 20);
            pr.nestedAddr = D(Off(p) + 72);
            pr.proxyAddr = D(Off(p) + 64);
            out->push_back(pr);
        }
    }
    return valid;
}

int main(int argc, char** argv) {
    if (argc < 4) { fprintf(stderr, "usage: %s <pid> <module-substring> <out.json>\n", argv[0]); return 2; }
    DWORD pid = (DWORD)strtoul(argv[1], NULL, 10);
    const char* modSub = argv[2];
    const char* outPath = argv[3];

    g_h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    if (!g_h) { fprintf(stderr, "OpenProcess(%lu) failed: %lu\n", pid, GetLastError()); return 3; }

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
    if (snap == INVALID_HANDLE_VALUE) { fprintf(stderr, "snapshot failed: %lu\n", GetLastError()); return 4; }
    MODULEENTRY32 me; me.dwSize = sizeof(me);
    bool found = false;
    if (Module32First(snap, &me)) {
        do {
            char lower[MAX_MODULE_NAME32 + 1]; strncpy_s(lower, me.szModule, _TRUNCATE);
            for (char* c = lower; *c; c++) *c = (char)tolower(*c);
            std::string want(modSub); for (auto& c : want) c = (char)tolower(c);
            if (strstr(lower, want.c_str())) {
                g_base = (uint32_t)(uintptr_t)me.modBaseAddr;
                g_size = (uint32_t)me.modBaseSize;
                found = true;
                fprintf(stderr, "module: %s base=0x%08X size=0x%X\n", me.szModule, g_base, g_size);
                break;
            }
        } while (Module32Next(snap, &me));
    }
    CloseHandle(snap);
    if (!found) { fprintf(stderr, "module '%s' not found in pid %lu\n", modSub, pid); return 5; }

    g_img.resize(g_size);
    const uint32_t CHUNK = 0x10000;
    uint32_t bad = 0;
    for (uint32_t o = 0; o < g_size; o += CHUNK) {
        SIZE_T got = 0;
        uint32_t n = (std::min)(CHUNK, g_size - o);
        if (!ReadProcessMemory(g_h, (LPCVOID)(uintptr_t)(g_base + o), &g_img[o], n, &got) || got != n) {
            memset(&g_img[o], 0, n); bad++;
        }
    }
    fprintf(stderr, "image read: %u bytes, unreadable chunks: %u\n", g_size, bad);

    // Scan for SendTable structs.
    std::vector<Table> tables;
    for (uint32_t o = 0; o + 20 <= g_size; o += 4) {
        uint32_t propsAddr = D(o);
        uint32_t nProps = D(o + 4);
        uint32_t namePtr = D(o + 8);
        if (!InMod(propsAddr) || nProps == 0 || nProps > 4096 || !InMod(namePtr)) continue;
        std::string name;
        if (!ReadStr(namePtr, name) || name.size() < 3 || name.size() > 120) continue;
        if (name.compare(0, 3, "DT_") != 0) continue;
        int valid = ValidateProps(propsAddr, nProps, NULL);
        if (valid < (int)nProps) continue;
        if (valid < 1) continue;
        Table t;
        t.addr = g_base + o;
        t.name = name;
        t.propsAddr = propsAddr;
        t.nProps = nProps;
        ValidateProps(propsAddr, nProps, &t.props);
        tables.push_back(t);
    }

    // Deduplicate by name (keep the entry with most props).
    std::map<std::string, Table> byName;
    for (auto& t : tables) {
        auto it = byName.find(t.name);
        if (it == byName.end() || it->second.props.size() < t.props.size()) byName[t.name] = t;
    }
    // addr -> name map for nested resolution
    std::map<uint32_t, std::string> addrName;
    for (auto& kv : byName) addrName[kv.second.addr] = kv.first;

    // Resolve nested DataTable props whose table struct was not captured by the name scan
    // (e.g. tables with nProps==0 or non-DT names). Parse the struct directly and insert it.
    std::function<bool(uint32_t)> addTableByAddr = [&](uint32_t addr)->bool {
        if (addrName.count(addr)) return true;
        uint32_t po = Off(addr);
        if (!InMod(addr) || po + 20 > g_size) return false;
        uint32_t propsAddr = D(po), nProps = D(po + 4), namePtr = D(po + 8);
        if (nProps > 4096) return false;
        std::string nm;
        if (!ReadStr(namePtr, nm) || nm.empty()) return false;
        Table t;
        t.addr = addr; t.name = nm; t.propsAddr = propsAddr; t.nProps = nProps;
        if (ValidateProps(propsAddr, nProps, &t.props) < (int)nProps) return false;
        byName[nm] = t;
        addrName[addr] = nm;
        return true;
    };
    for (int pass = 0; pass < 16; pass++) {
        bool changed = false;
        for (auto& kv : byName) {
            for (auto& pr : kv.second.props) {
                if (pr.type == 6 && pr.nestedAddr && addTableByAddr(pr.nestedAddr)) changed = true;
            }
        }
        if (!changed) break;
    }

    // Resolve nested tables (prop type 6) and nested-of-nested lazily by name lookup.
    for (auto& kv : byName) {
        for (auto& pr : kv.second.props) {
            if (pr.type == 6 && pr.nestedAddr) {
                auto it = addrName.find(pr.nestedAddr);
                if (it != addrName.end()) pr.nested = it->second;
                else {
                    // Try parse the nested table directly.
                    uint32_t po = Off(pr.nestedAddr);
                    if (po + 20 <= g_size) {
                        std::string nn;
                        if (ReadStr(D(po + 8), nn) && nn.compare(0, 3, "DT_") == 0) pr.nested = nn;
                    }
                }
            }
        }
    }

    FILE* f = NULL;
    if (fopen_s(&f, outPath, "wb") != 0 || !f) { fprintf(stderr, "cannot open %s\n", outPath); return 6; }
    fprintf(f, "{\n  \"module\": {\"name\": \"%s\", \"base\": \"0x%08X\", \"size\": %u},\n", modSub, g_base, g_size);
    fprintf(f, "  \"tableCount\": %u,\n  \"tables\": [\n", (unsigned)byName.size());
    bool first = true;
    for (auto& kv : byName) {
        Table& t = kv.second;
        if (!first) fprintf(f, ",\n");
        first = false;
        fprintf(f, "    {\"name\": \"%s\", \"addr\": \"0x%08X\", \"propCount\": %u, \"props\": [", Esc(t.name).c_str(), t.addr, (unsigned)t.props.size());
        bool fp = true;
        for (auto& pr : t.props) {
            if (!fp) fprintf(f, ", ");
            fp = false;
            // low/high only meaningful for DPT_Float (type 1); other types carry uninitialized bytes.
            float lo = (pr.type == 1) ? pr.low : 0.0f;
            float hi = (pr.type == 1) ? pr.high : 0.0f;
            fprintf(f, "{\"name\": \"%s\", \"type\": %u, \"bits\": %u, \"flags\": %u, \"elements\": %u, \"offset\": %u, \"low\": %g, \"high\": %g, \"nested\": ",
                Esc(pr.name).c_str(), pr.type, pr.bits, pr.flags, pr.elements, pr.offset, lo, hi);
            if (pr.nested.empty()) fprintf(f, "null");
            else fprintf(f, "\"%s\"", Esc(pr.nested).c_str());
            fprintf(f, ", \"proxy\": \"0x%08X\"}", pr.proxyAddr);
        }
        fprintf(f, "]}");
    }
    fprintf(f, "\n  ]\n}\n");
    fclose(f);

    size_t totalProps = 0;
    for (auto& kv : byName) totalProps += kv.second.props.size();
    printf("tables=%u props=%zu -> %s\n", (unsigned)byName.size(), totalProps, outPath);
    return 0;
}

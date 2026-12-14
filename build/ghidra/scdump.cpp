// scdump — dump the ServerClass linked list from a live 32-bit Source engine process.
// ServerClass layout (public/server_class.h, 32-bit):
//   +0  char        *m_pNetworkName
//   +4  SendTable   *m_pTable
//   +8  ServerClass *m_pNext
//   +12 int          m_ClassID
//   +16 int          m_InstanceBaselineIndex
// The list is built at static-init time (IMPLEMENT_SERVERCLASS_ST), kept
// alphabetically sorted by V_stricmp, and the engine assigns m_ClassID in list order.
//
// usage: scdump.exe <pid> <module-substring> [out.json]
//        scdump.exe <pid> <module-substring> --peek <rva>

#include <windows.h>
#include <psapi.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <map>
#include <algorithm>

struct ModInfo { uintptr_t base = 0; size_t size = 0; };

static bool FindModule(DWORD pid, const char *substr, ModInfo &m) {
	HANDLE h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
	if (!h) { printf("OpenProcess(query) failed %lu\n", GetLastError()); return false; }
	HMODULE mods[2048]; DWORD need = 0; bool ok = false;
	if (EnumProcessModulesEx(h, mods, sizeof(mods), &need, LIST_MODULES_ALL)) {
		DWORD n = need / sizeof(HMODULE); if (n > 2048) n = 2048;
		char sub[128]; _snprintf_s(sub, sizeof(sub), _TRUNCATE, "%s", substr);
		for (char *p = sub; *p; ++p) *p = (char)tolower((unsigned char)*p);
		for (DWORD i = 0; i < n; ++i) {
			char path[MAX_PATH * 2]; path[0] = 0;
			if (!GetModuleFileNameExA(h, mods[i], path, sizeof(path))) continue;
			char low[MAX_PATH * 2]; _snprintf_s(low, sizeof(low), _TRUNCATE, "%s", path);
			for (char *p = low; *p; ++p) *p = (char)tolower((unsigned char)*p);
			if (!strstr(low, sub)) continue;
			MODULEINFO mi; memset(&mi, 0, sizeof(mi));
			if (!GetModuleInformation(h, mods[i], &mi, sizeof(mi))) continue;
			if (!ok || mi.SizeOfImage > m.size) { m.base = (uintptr_t)mi.lpBaseOfDll; m.size = mi.SizeOfImage; ok = true; }
		}
	} else {
		printf("EnumProcessModulesEx failed %lu\n", GetLastError());
	}
	CloseHandle(h);
	return ok;
}

static bool IsPrintable(const char *s) {
	if (!s[0]) return false;
	for (const char *p = s; *p; ++p) if ((unsigned char)*p < 0x20 || (unsigned char)*p > 0x7E) return false;
	return true;
}

// Class network names in retail 2026 are not all "C"+uppercase (e.g. "Charger"),
// so accept any identifier that starts with an uppercase letter.
static bool LooksLikeClassName(const char *s) {
	if (!s[0] || !(s[0] >= 'A' && s[0] <= 'Z')) return false;
	size_t n = strlen(s);
	if (n < 3 || n > 80) return false;
	for (size_t i = 0; i < n; ++i) {
		char c = s[i];
		if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) return false;
	}
	return true;
}

struct SC {
	uint32_t rva = 0;
	uint32_t nameRva = 0;
	uint32_t tableRva = 0;
	uint32_t nextRva = 0;
	int32_t  classId = 0;
	std::string name;
};

int main(int argc, char **argv) {
	if (argc < 3) { printf("usage: scdump.exe <pid> <module-substring> [out.json] | --peek <rva>\n"); return 2; }
	DWORD pid = (DWORD)strtoul(argv[1], nullptr, 0);
	const char *mod = argv[2];
	const char *outPath = (argc > 3 && strcmp(argv[3], "--peek") != 0) ? argv[3] : nullptr;

	ModInfo mi;
	if (!FindModule(pid, mod, mi)) { printf("module %s not found in pid %u\n", mod, pid); return 1; }
	printf("pid=%u module=%s base=0x%p size=0x%zx\n", pid, mod, (void*)mi.base, mi.size);

	HANDLE h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
	if (!h) { printf("OpenProcess failed %lu\n", GetLastError()); return 1; }

	std::vector<uint8_t> img(mi.size);
	if (!ReadProcessMemory(h, (LPCVOID)mi.base, img.data(), mi.size, nullptr)) {
		size_t done = 0;
		while (done < mi.size) {
			size_t chunk = (std::min)((size_t)64 * 1024, mi.size - done);
			SIZE_T g = 0;
			if (ReadProcessMemory(h, (LPCVOID)(mi.base + done), img.data() + done, chunk, &g) && g) done += g;
			else done += chunk;
		}
	}

	if (argc > 4 && strcmp(argv[3], "--peek") == 0) {
		uint32_t rva = (uint32_t)strtoul(argv[4], nullptr, 0);
		if (rva + 32 > img.size()) { printf("rva out of range\n"); return 1; }
		printf("peek rva=0x%06X bytes:", rva);
		for (int i = 0; i < 32; ++i) printf(" %02X", img[rva + i]);
		printf("\n");
		uint32_t v[8]; memcpy(v, img.data() + rva, 32);
		printf("u32: 0x%08X 0x%08X 0x%08X 0x%08X 0x%08X 0x%08X 0x%08X 0x%08X\n", v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7]);
		uint32_t np = v[0] - (uint32_t)mi.base;
		if (v[0] >= mi.base && v[0] < mi.base + mi.size) {
			char nm[96]; nm[0] = 0; size_t cap = (std::min)(sizeof(nm) - 1, img.size() - np);
			memcpy(nm, img.data() + np, cap); nm[cap] = 0;
			printf("name@0x%06X: \"%s\"\n", np, nm);
		} else printf("name ptr outside module: 0x%08X\n", v[0]);
		CloseHandle(h);
		return 0;
	}

	std::map<uint32_t, SC> byRva;
	std::map<std::string, int> nameCount;
	size_t scanned = 0;

	for (size_t off = 0; off + 20 <= img.size(); off += 4) {
		uint32_t namePtr, tablePtr, nextPtr; int32_t classId;
		memcpy(&namePtr, img.data() + off + 0, 4);
		memcpy(&tablePtr, img.data() + off + 4, 4);
		memcpy(&nextPtr, img.data() + off + 8, 4);
		memcpy(&classId, img.data() + off + 12, 4);
		if (classId < 0 || classId > 4095) continue;
		if (nextPtr != 0 && (nextPtr < mi.base || nextPtr >= mi.base + mi.size)) continue;
		if (tablePtr != 0 && (tablePtr < mi.base || tablePtr >= mi.base + mi.size)) continue;
		if (namePtr < mi.base || namePtr >= mi.base + mi.size) continue;
		uint32_t nameRva = namePtr - (uint32_t)mi.base;
		if (nameRva + 1 >= img.size()) continue;
		char nm[96]; nm[0] = 0;
		size_t avail = img.size() - nameRva; size_t cap = avail < sizeof(nm) ? avail : sizeof(nm);
		memcpy(nm, img.data() + nameRva, cap - 1); nm[cap - 1] = 0;
		if (!IsPrintable(nm) || !LooksLikeClassName(nm)) continue;

		if (tablePtr != 0) {
			uint32_t tableRva = tablePtr - (uint32_t)mi.base;
			if (tableRva + 12 >= img.size()) continue;
			uint32_t tnamePtr; memcpy(&tnamePtr, img.data() + tableRva + 8, 4);
			if (tnamePtr < mi.base || tnamePtr >= mi.base + mi.size) continue;
			uint32_t tnameRva = tnamePtr - (uint32_t)mi.base;
			char tn[64]; tn[0] = 0;
			size_t tavail = img.size() - tnameRva; size_t tcap = tavail < sizeof(tn) ? tavail : sizeof(tn);
			memcpy(tn, img.data() + tnameRva, tcap - 1); tn[tcap - 1] = 0;
			if (!IsPrintable(tn) || strncmp(tn, "DT_", 3) != 0) continue;
		}

		scanned++;
		SC s; s.rva = (uint32_t)off; s.nameRva = nameRva; s.tableRva = tablePtr ? tablePtr - (uint32_t)mi.base : 0;
		s.nextRva = nextPtr ? nextPtr - (uint32_t)mi.base : 0; s.classId = classId; s.name = nm;
		byRva[s.rva] = s;
		nameCount[nm]++;
	}
	printf("candidates=%zu uniqueNames=%zu\n", byRva.size(), nameCount.size());

	// Walk the linked list. Start from every node nobody points at, keep the longest run.
	std::vector<const SC *> best;
	for (auto &kv : byRva) {
		const SC *s = &kv.second;
		bool isTarget = false;
		for (auto &kv2 : byRva) if (kv2.second.nextRva == s->rva && kv2.second.rva != s->rva) { isTarget = true; break; }
		if (isTarget) continue;
		std::vector<const SC *> cur;
		const SC *p = s;
		size_t guard = 0;
		while (p && guard++ < 4096) {
			cur.push_back(p);
			if (!p->nextRva) break;
			auto it = byRva.find(p->nextRva);
			if (it == byRva.end()) break;
			p = &it->second;
		}
		if (cur.size() > best.size()) best = cur;
	}
	const std::vector<const SC *> &chain = best;
	printf("chain_len=%zu\n", chain.size());
	if (!chain.empty()) printf("first=%s (id=%d)  last=%s (id=%d)\n", chain.front()->name.c_str(), chain.front()->classId,
		chain.back()->name.c_str(), chain.back()->classId);

	for (size_t i = 0; i < chain.size(); ++i) {
		if (i >= 12 && i + 3 < chain.size()) { if (i == 12) printf("  ...\n"); continue; }
		printf("  [%3zu] id=%4d %-46s rva=0x%06X next=0x%06X table=0x%06X\n", i, chain[i]->classId, chain[i]->name.c_str(),
			chain[i]->rva, chain[i]->nextRva, chain[i]->tableRva);
	}

	if (outPath) {
		FILE *f = fopen(outPath, "wb");
		if (!f) { printf("cannot open %s\n", outPath); return 1; }
		char modEsc[512]; { const char *s = mod; char *d = modEsc; while (*s && d < modEsc + sizeof(modEsc) - 2) { if (*s == '\\' || *s == '"') *d++ = '\\'; *d++ = *s++; } *d = 0; }
		fprintf(f, "{\n  \"module\": \"%s\",\n  \"base\": \"0x%p\",\n  \"count\": %zu,\n  \"classes\": [\n", modEsc, (void*)mi.base, chain.size());
		for (size_t i = 0; i < chain.size(); ++i) {
			fprintf(f, "    {\"index\": %zu, \"classId\": %d, \"name\": \"%s\", \"rva\": \"0x%06X\", \"nextRva\": \"0x%06X\", \"tableRva\": \"0x%06X\"}%s\n",
				i, chain[i]->classId, chain[i]->name.c_str(), chain[i]->rva, chain[i]->nextRva, chain[i]->tableRva,
				(i + 1 < chain.size()) ? "," : "");
		}
		fprintf(f, "  ],\n  \"all\": [\n");
		std::vector<const SC *> allv;
		for (auto &kv : byRva) allv.push_back(&kv.second);
		std::sort(allv.begin(), allv.end(), [](const SC *a, const SC *b) { return _stricmp(a->name.c_str(), b->name.c_str()) < 0; });
		for (size_t i = 0; i < allv.size(); ++i) {
			fprintf(f, "    {\"classId\": %d, \"name\": \"%s\", \"rva\": \"0x%06X\", \"nextRva\": \"0x%06X\"}%s\n",
				allv[i]->classId, allv[i]->name.c_str(), allv[i]->rva, allv[i]->nextRva, (i + 1 < allv.size()) ? "," : "");
		}
		fprintf(f, "  ]\n}\n");
		fclose(f);
		printf("wrote %s\n", outPath);
	}
	CloseHandle(h);
	return 0;
}

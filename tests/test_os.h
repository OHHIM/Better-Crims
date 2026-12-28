#pragma once
#include <map>
#include <string>
#include <sys/uio.h>
#include <unistd.h>
typedef size_t SIZE_T; typedef void* HMODULE; typedef const char* LPCSTR;
#define GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS 4
#define GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT 2
inline std::map<std::string, std::string> INI;
inline int GetCurrentProcess() { return 0; }
inline bool ReadProcessMemory(int, const void* f, void* t, size_t n, SIZE_T* g) { iovec l{t, n}, r{const_cast<void*>(f), n}; ssize_t k = process_vm_readv(getpid(), &l, 1, &r, 1, 0); *g = k < 0 ? 0 : k; return k == (ssize_t)n; }
inline long InterlockedIncrement(volatile long* p) { return __sync_add_and_fetch(p, 1); }
inline unsigned GetPrivateProfileIntA(const char* s, const char* k, int d, const char*) { auto i = INI.find(std::string(s) + "/" + k); return i == INI.end() ? d : atoi(i->second.c_str()); }
inline unsigned GetPrivateProfileStringA(const char* s, const char* k, const char* d, char* o, unsigned n, const char*) { auto i = INI.find(std::string(s) + "/" + k); snprintf(o, n, "%s", i == INI.end() ? d : i->second.c_str()); return strlen(o); }
inline int WritePrivateProfileStringA(const char* s, const char* k, const char* v, const char*) { INI[std::string(s) + "/" + k] = v; return 1; }
inline int GetModuleHandleExA(int, LPCSTR, HMODULE*) { return 1; }
inline unsigned GetModuleFileNameA(HMODULE, char* o, unsigned n) { snprintf(o, n, "C:/x/partner-memory.asi"); return strlen(o); }

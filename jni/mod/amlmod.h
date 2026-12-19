#ifndef __AMLMOD_H
#define __AMLMOD_H

#include <stdint.h>
#include <stddef.h>

#ifdef __arm__
    #define AML32
#elif defined(__aarch64__)
    #define AML64
#endif

class ModInfo
{
public:
    const char* szGUID;
    const char* szName;
    const char* szVersion;
    const char* szAuthor;

    ModInfo(const char* guid, const char* name, const char* ver, const char* author)
        : szGUID(guid), szName(name), szVersion(ver), szAuthor(author) {}
};

#define MYMOD(_guid, _name, _version, _author) \
    static ModInfo modinfo(#_guid, #_name, #_version, #_author); \
    extern "C" __attribute__((visibility("default"))) ModInfo* __GetModInfo() { return &modinfo; }

#define SET_TO(_a, _b) *(void**)&(_a) = (void*)(_b)

#define DECL_HOOK(_ret, _name, ...) \
    _ret (*_name)(__VA_ARGS__); \
    _ret HookOf_##_name(__VA_ARGS__)

#define DECL_HOOKv(_name, ...) \
    void (*_name)(__VA_ARGS__); \
    void HookOf_##_name(__VA_ARGS__)

#define HOOK(_name, _fnAddr) \
    aml->Hook((void*)(_fnAddr), (void*)(HookOf_##_name), (void**)&(_name))

class IAML
{
public:
    virtual uintptr_t GetLib(const char* szLib) = 0;
    virtual uintptr_t GetAddr(uintptr_t handle, const char* szSym) = 0;
    virtual void Hook(void* handle, void* fnAddress, void** orgFnAddress) = 0;
    virtual void HookPLT(void* handle, void* fnAddress, void** orgFnAddress) = 0;
    virtual int Unprot(uintptr_t handle, size_t len = 4096) = 0;
    virtual void Write(uintptr_t dest, uintptr_t src, size_t size) = 0;
    virtual void Read(uintptr_t src, uintptr_t dest, size_t size) = 0;
    virtual int PlaceNOP(uintptr_t addr, size_t count = 1) = 0;
    virtual int PlaceJMP(uintptr_t addr, uintptr_t dest) = 0;
    virtual int PlaceRET(uintptr_t addr) = 0;
    virtual const char* GetDataPath() = 0;
    virtual const char* GetAndroidDataPath() = 0;
    virtual void* GetLibHandle(const char* soLib) = 0;
    virtual void* GetSym(void* handle, const char* sym) = 0;
};

extern IAML* aml;

#endif // __AMLMOD_H

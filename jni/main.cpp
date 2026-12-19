#include <mod/amlmod.h>
#include <mod/logger.h>
#include <dlfcn.h>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <vector>

MYMOD(net.custom.ramgore, RamGore, 1.2, CustomAuthor)

IAML* aml = nullptr;
ILogger* logger = nullptr;

// Helper otomatis mengambil pointer aml & logger dari semua versi AML
void EnsureAMLInterfaces()
{
    if (!aml) {
        void* hAML = dlopen("libAML.so", RTLD_NOW | RTLD_NOLOAD);
        if (!hAML) hAML = RTLD_DEFAULT;

        IAML** pAml = (IAML**)dlsym(hAML, "aml");
        if (pAml && *pAml) aml = *pAml;
        else aml = (IAML*)dlsym(hAML, "g_pAML");
    }
    if (!logger) {
        void* hAML = dlopen("libAML.so", RTLD_NOW | RTLD_NOLOAD);
        if (!hAML) hAML = RTLD_DEFAULT;

        ILogger** pLog = (ILogger**)dlsym(hAML, "logger");
        if (pLog && *pLog) logger = *pLog;
        else logger = (ILogger*)dlsym(hAML, "g_pLogger");
    }
}

// Mendukung AML versi baru (GetInterface)
extern "C" __attribute__((visibility("default"))) void GetInterface(void* pAML, void* pLogger)
{
    if (pAML) aml = (IAML*)pAML;
    if (pLogger) logger = (ILogger*)pLogger;
}

// Mendukung AML versi standar (RegisterInterface)
extern "C" __attribute__((visibility("default"))) void RegisterInterface(void* interfacePtr, const char* interfaceName)
{
    if (!interfacePtr || !interfaceName) return;
    if (strcmp(interfaceName, "AML") == 0) aml = (IAML*)interfacePtr;
    else if (strcmp(interfaceName, "Logger") == 0) logger = (ILogger*)interfacePtr;
}

// Opsional entry point untuk beberapa varian AML
extern "C" __attribute__((visibility("default"))) void OnModPreLoad()
{
    EnsureAMLInterfaces();
}

struct CVector {
    float x, y, z;
    float Magnitude() const {
        return sqrtf(x * x + y * y + z * z);
    }
};

struct GoreTask {
    void* ped;
    int partsCount;
    CVector impactDir;
    int delayFrames;
};

std::vector<GoreTask> g_GoreQueue;

uintptr_t pGTASA = 0;
void* hGTASA = nullptr;

void* (*FindPlayerPed)(int playerId) = nullptr;
void (*RemoveBodyPart)(void* ped, int boneId, signed char dir) = nullptr;
void (*AddBlood)(void* g_fx, CVector& pos, CVector& dir, int amount, float fArg) = nullptr;
void* g_fx = nullptr;

inline uint8_t GetEntityType(void* entity) {
    return (*(uint8_t*)((uintptr_t)entity + 0x36)) & 0x07;
}

inline CVector GetMoveSpeed(void* physical) {
    return *(CVector*)((uintptr_t)physical + 0x48);
}

inline CVector GetEntityPos(void* entity) {
    uintptr_t matrix = *(uintptr_t*)((uintptr_t)entity + 0x14);
    if (matrix) return *(CVector*)(matrix + 0x30);
    return *(CVector*)((uintptr_t)entity + 0x04);
}

inline bool IsPedValid(void* ped) {
    if (!ped) return false;
    uintptr_t rwObject = *(uintptr_t*)((uintptr_t)ped + 0x18);
    return (rwObject != 0);
}

void DismemberMultipleParts(void* ped, int partsToRemove, const CVector& impactDir)
{
    if (!IsPedValid(ped) || !RemoveBodyPart) return;

    int shuffledBones[5] = { 5, 6, 7, 8, 9 };
    for (int i = 4; i > 0; i--) {
        int j = rand() % (i + 1);
        int temp = shuffledBones[i];
        shuffledBones[i] = shuffledBones[j];
        shuffledBones[j] = temp;
    }

    if (partsToRemove > 5) partsToRemove = 5;
    CVector pedPos = GetEntityPos(ped);

    for (int i = 0; i < partsToRemove; i++) {
        int boneId = shuffledBones[i];
        RemoveBodyPart(ped, boneId, 1);

        if (AddBlood && g_fx) {
            CVector bloodPos = pedPos;
            bloodPos.z += (boneId == 5) ? 0.75f : (boneId <= 7 ? 0.45f : 0.10f);

            CVector spreadDir = {
                impactDir.x + ((rand() % 100 - 50) * 0.004f),
                impactDir.y + ((rand() % 100 - 50) * 0.004f),
                0.35f + ((rand() % 50) * 0.005f)
            };
            AddBlood(g_fx, bloodPos, spreadDir, 12, 1.0f);
        }
    }
}

DECL_HOOKv(GameProcess)
{
    GameProcess();

    if (g_GoreQueue.empty()) return;

    for (size_t i = 0; i < g_GoreQueue.size(); ) {
        if (g_GoreQueue[i].delayFrames > 0) {
            g_GoreQueue[i].delayFrames--;
            i++;
        } else {
            DismemberMultipleParts(
                g_GoreQueue[i].ped,
                g_GoreQueue[i].partsCount,
                g_GoreQueue[i].impactDir
            );
            g_GoreQueue.erase(g_GoreQueue.begin() + i);
        }
    }
}

DECL_HOOKv(ComputeDamageResponse, void* calc, void* ped, void* damageResponse, bool bSpeak)
{
    ComputeDamageResponse(calc, ped, damageResponse, bSpeak);

    if (!calc || !ped || !RemoveBodyPart) return;
    if (FindPlayerPed && ped == FindPlayerPed(-1)) return;

    void* damager = *(void**)((uintptr_t)calc + 0x00);
    int weaponType = *(int*)((uintptr_t)calc + 0x08);

    if (damager && (GetEntityType(damager) == 2 || weaponType == 49 || weaponType == 50))
    {
        float speed = 0.0f;
        CVector impactDir = { 0.0f, 0.0f, 0.35f };

        if (GetEntityType(damager) == 2) {
            CVector vSpeed = GetMoveSpeed(damager);
            speed = vSpeed.Magnitude();
            impactDir = { vSpeed.x * 0.55f, vSpeed.y * 0.55f, 0.35f };
        } else {
            speed = 0.40f;
        }

        if (speed >= 0.35f)
        {
            int partsCount = 2;
            if (speed >= 0.68f) partsCount = 5;
            else if (speed >= 0.50f) partsCount = 3 + (rand() % 2);
            else partsCount = 2 + (rand() % 2);

            for (const auto& item : g_GoreQueue) {
                if (item.ped == ped) return;
            }
            g_GoreQueue.push_back({ ped, partsCount, impactDir, 3 });
        }
    }
}

void* ResolveSymbol(const char* symName, uintptr_t fallbackRva) {
    void* sym = aml->GetSym(hGTASA, symName);
    if (!sym && fallbackRva != 0) {
        sym = (void*)(pGTASA + fallbackRva + 1);
    }
    return sym;
}

extern "C" __attribute__((visibility("default"))) void OnModLoad()
{
    EnsureAMLInterfaces();
    if (!aml) return;

    srand(time(nullptr));
    if (logger) {
        logger->SetTag("RamGore");
        logger->Info("Memuat RamGore (Ragdoll-Safe 32-bit)...");
    }

    hGTASA = aml->GetLibHandle("libGTASA.so");
    pGTASA = aml->GetLib("libGTASA.so");

    if (!pGTASA || !hGTASA) {
        if (logger) logger->Error("Gagal menemukan libGTASA.so!");
        return;
    }

    SET_TO(FindPlayerPed,  aml->GetSym(hGTASA, "_Z13FindPlayerPedi"));
    SET_TO(RemoveBodyPart, ResolveSymbol("_ZN4CPed14RemoveBodyPartEia", 0x004acf9c));
    SET_TO(AddBlood,       aml->GetSym(hGTASA, "_ZN4Fx_c8AddBloodER7CVectorS1_if"));
    SET_TO(g_fx,           aml->GetSym(hGTASA, "g_fx"));

    void* symDamageCalc = ResolveSymbol(
        "_ZN28CPedDamageResponseCalculator21ComputeDamageResponseEP4CPedR18CPedDamageResponseb",
        0x00371aec
    );
    void* symGameProcess = aml->GetSym(hGTASA, "_ZN5CGame7ProcessEv");

    if (symDamageCalc && symGameProcess && RemoveBodyPart) {
        HOOK(ComputeDamageResponse, symDamageCalc);
        HOOK(GameProcess, symGameProcess);
        if (logger) logger->Info("RamGore Ragdoll-Safe berhasil dimuat!");
    } else {
        if (logger) logger->Error("Gagal memasang salah satu hook!");
    }
}

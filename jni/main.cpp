#include <mod/amlmod.h>
#include <mod/logger.h>
#include <dlfcn.h>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <ctime>

MYMOD(net.user.ramgore, RamGore, 1.2, Kamu)

__attribute__((visibility("default"))) IAML* aml = nullptr;
__attribute__((visibility("default"))) ILogger* logger = nullptr;

// Helper mengambil antarmuka AML dari memori proses aktif (RTLD_DEFAULT) tanpa dlopen baru
void InitAML()
{
    if (aml) return;

    // 1. Cek simbol global 'aml' di memori proses utama
    IAML** pGlobalAml = (IAML**)dlsym(RTLD_DEFAULT, "aml");
    if (pGlobalAml && *pGlobalAml) {
        aml = *pGlobalAml;
        return;
    }

    // 2. Cek fungsi GetInterface milik AML di proses utama
    void* (*fnGetInterface)(const char*) = (void* (*)(const char*))dlsym(RTLD_DEFAULT, "GetInterface");
    if (fnGetInterface) {
        aml = (IAML*)fnGetInterface("AMLInterface");
        if (!aml) aml = (IAML*)fnGetInterface("AML");
    }
}

struct CVector {
    float x, y, z;
    float Magnitude() const {
        return sqrtf(x * x + y * y + z * z);
    }
};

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

    // 5 = Kepala, 6 = Lengan Kanan, 7 = Lengan Kiri, 8 = Kaki Kanan, 9 = Kaki Kiri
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

        // Kecepatan 60 km/h ke atas (0.35f)
        if (speed >= 0.35f)
        {
            int partsCount = 2;
            if (speed >= 0.68f) partsCount = 5;
            else if (speed >= 0.50f) partsCount = 3 + (rand() % 2);
            else partsCount = 2 + (rand() % 2);

            DismemberMultipleParts(ped, partsCount, impactDir);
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
    InitAML();
    if (!aml) return;

    srand(time(nullptr));

    hGTASA = aml->GetLibHandle("libGTASA.so");
    pGTASA = aml->GetLib("libGTASA.so");

    if (!pGTASA || !hGTASA) return;

    SET_TO(FindPlayerPed,  aml->GetSym(hGTASA, "_Z13FindPlayerPedi"));
    SET_TO(RemoveBodyPart, ResolveSymbol("_ZN4CPed14RemoveBodyPartEia", 0x004acf9c));
    SET_TO(AddBlood,       aml->GetSym(hGTASA, "_ZN4Fx_c8AddBloodER7CVectorS1_if"));
    SET_TO(g_fx,           aml->GetSym(hGTASA, "g_fx"));

    void* symDamageCalc = ResolveSymbol(
        "_ZN28CPedDamageResponseCalculator21ComputeDamageResponseEP4CPedR18CPedDamageResponseb",
        0x00371aec
    );

    if (symDamageCalc && RemoveBodyPart) {
        HOOK(ComputeDamageResponse, symDamageCalc);
    }
}

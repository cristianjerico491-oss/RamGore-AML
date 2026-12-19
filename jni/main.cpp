#include <mod/amlmod.h>
#include <mod/logger.h>
#include <dlfcn.h>
#include <cmath>
#include <cstdlib>
#include <ctime>

MYMOD(net.user.ramgore, RamGore, 1.2, Kamu)

IAML* aml = nullptr;
ILogger* logger = nullptr;

// Struktur CVector & offset persis sesuai HookOf_ComputeDamageResponse kamu
struct CVector {
    float x, y, z;
};

uintptr_t hGTASA = 0;

void* (*FindPlayerPed)(int playerId) = nullptr;
void (*RemoveBodyPart)(void* ped, int boneId, signed char dir) = nullptr;
void (*AddBlood)(void* g_fx, CVector& pos, CVector& dir, int amount, float fArg) = nullptr;
void* g_fx = nullptr;

inline bool IsPedValid(void* ped) {
    if (!ped) return false;
    uintptr_t rwObject = *(uintptr_t*)((uintptr_t)ped + 0x18);
    return (rwObject != 0);
}

inline CVector GetEntityPos(void* entity) {
    uintptr_t matrix = *(uintptr_t*)((uintptr_t)entity + 0x14);
    if (matrix) return *(CVector*)(matrix + 0x30);
    return *(CVector*)((uintptr_t)entity + 0x04);
}

// ID Tulang ePedNode GTA SA Android (terkonfirmasi bone 3 = Kepala dari dump kamu):
// 3 = Kepala, 4 = Lengan Kanan, 5 = Lengan Kiri, 6 = Kaki Kanan, 7 = Kaki Kiri
void DismemberMultipleParts(void* ped, int partsToRemove, float vx, float vy)
{
    if (!IsPedValid(ped) || !RemoveBodyPart) return;

    int bones[5] = { 3, 4, 5, 6, 7 };

    // Acak urutan ke-5 bagian tubuh agar bervariasi tiap tabrakan
    for (int i = 4; i > 0; i--) {
        int j = rand() % (i + 1);
        int tmp = bones[i];
        bones[i] = bones[j];
        bones[j] = tmp;
    }

    if (partsToRemove > 5) partsToRemove = 5;
    CVector pedPos = GetEntityPos(ped);

    for (int i = 0; i = 0.28f)
    {
        int partsCount = 2;
        if (speed >= 0.55f) {
            partsCount = 5; // >115 km/h: hancur total (kepala, 2 lengan, 2 kaki putus semua)
        } else if (speed >= 0.40f) {
            partsCount = 3 + (rand() % 2); // 85-115 km/h: 3-4 bagian tubuh putus acak
        } else {
            partsCount = 2 + (rand() % 2); // 60-85 km/h: 2-3 bagian tubuh putus acak
        }

        DismemberMultipleParts(ped, partsCount, vx, vy);
    }
}

extern "C" __attribute__((visibility("default"))) void OnModLoad()
{
    // Persis urutan baris ddba-dddc di disassembly file 170 KB kamu yang work:
    // dlopen(NULL, RTLD_NOW) -> dlsym(h, "GetInterface") -> fn("AMLInterface")
    void* hMain = dlopen(nullptr, RTLD_NOW);
    if (hMain) {
        typedef void* (*GetInterfaceFn)(const char*);
        GetInterfaceFn fnGetInterface = (GetInterfaceFn)dlsym(hMain, "GetInterface");
        if (fnGetInterface) {
            aml = (IAML*)fnGetInterface("AMLInterface");
        }
    }

    if (!aml) return;

    srand(time(nullptr));

    // Ambil handle libGTASA.so menggunakan vtable [0] GetLib
    hGTASA = aml->GetLib("libGTASA.so");
    if (!hGTASA) return;

    // Ambil alamat fungsi menggunakan vtable [1] GetAddr (persis seperti baris dd44-dd58)
    SET_TO(FindPlayerPed,  aml->GetAddr(hGTASA, "_Z13FindPlayerPedi"));
    SET_TO(RemoveBodyPart, aml->GetAddr(hGTASA, "_ZN4CPed14RemoveBodyPartEia"));
    SET_TO(AddBlood,       aml->GetAddr(hGTASA, "_ZN4Fx_c8AddBloodER7CVectorS1_if"));
    SET_TO(g_fx,           aml->GetAddr(hGTASA, "g_fx"));

    uintptr_t addrDamageCalc = aml->GetAddr(
        hGTASA,
        "_ZN28CPedDamageResponseCalculator21ComputeDamageResponseEP4CPedR18CPedDamageResponseb"
    );

    if (addrDamageCalc && RemoveBodyPart) {
        HOOK(ComputeDamageResponse, addrDamageCalc);
    }
}

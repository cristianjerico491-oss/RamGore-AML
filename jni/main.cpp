#include <mod/amlmod.h>
#include <mod/logger.h>
#include <dlfcn.h>
#include <cmath>
#include <cstdlib>
#include <ctime>

MYMOD(net.user.ramgore, RamGore, 1.3, Kamu)

IAML* aml = nullptr;
ILogger* logger = nullptr;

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

// Terkonfirmasi langsung dari disassembly baris dc92-dcbe:
// RemoveBodyPart(ped, boneId, 0) untuk bone 1..7 (Kepala, Lengan Kanan/Kiri, Kaki Kanan/Kiri)
void DismemberMultipleParts(void* ped, int partsToRemove, float vx, float vy)
{
    if (!IsPedValid(ped) || !RemoveBodyPart) return;

    // 1 = Kepala/Upper, 2 = Lengan Kanan, 3 = Lengan Kiri, 4 = Kaki Kanan, 5 = Kaki Kiri
    int bones[5] = { 1, 2, 3, 4, 5 };

    // Acak urutan ke-5 bagian tubuh agar bervariasi setiap tabrakan
    for (int i = 4; i > 0; i--) {
        int j = rand() % (i + 1);
        int tmp = bones[i];
        bones[i] = bones[j];
        bones[j] = tmp;
    }

    if (partsToRemove > 5) partsToRemove = 5;
    CVector pedPos = GetEntityPos(ped);

    for (int i = 0; partsToRemove > i; i++) {
        int boneId = bones[i];
        // Argumen ke-3 adalah 0 (terkonfirmasi dari baris dc96: movs r2, #0x0)
        RemoveBodyPart(ped, boneId, 0);

        if (AddBlood && g_fx) {
            CVector bloodPos = pedPos;
            bloodPos.z += (boneId == 1) ? 0.75f : (3 >= boneId ? 0.45f : 0.10f);

            CVector spreadDir = {
                vx * 0.65f + ((rand() % 100 - 50) * 0.004f),
                vy * 0.65f + ((rand() % 100 - 50) * 0.004f),
                0.35f + ((rand() % 50) * 0.005f)
            };
            AddBlood(g_fx, bloodPos, spreadDir, 15, 1.0f);
        }
    }
}

DECL_HOOKv(ComputeDamageResponse, void* calc, void* ped, void* damageResponse, bool bSpeak)
{
    ComputeDamageResponse(calc, ped, damageResponse, bSpeak);

    if (!calc || !ped || !RemoveBodyPart) return;
    if (FindPlayerPed && ped == FindPlayerPed(-1)) return;

    // Baris dc50: m_weaponType berada di offset +0x0C (51 = RAMMEDBYCAR, 52 = RUNOVERBYCAR)
    int weaponType = *(int*)((uintptr_t)calc + 0x0C);
    void* damager = *(void**)((uintptr_t)calc + 0x00);

    if (!damager) return;

    uint8_t entityType = (*(uint8_t*)((uintptr_t)damager + 0x36)) & 0x07;

    // Cek weaponType 51/52 (terkonfirmasi baris dc52) ATAU damager adalah kendaraan (Type 2)
    if (weaponType != 51 && weaponType != 52 && entityType != 2) return;

    // Baris dc60-dc6c: baca kecepatan dari offset +0x44 (#68), +0x48 (#72), +0x4C (#76)
    float vx = *(float*)((uintptr_t)damager + 0x44);
    float vy = *(float*)((uintptr_t)damager + 0x48);
    float vz = *(float*)((uintptr_t)damager + 0x4C);
    float speed = sqrtf(vx * vx + vy * vy + vz * vz);

    // Kecepatan 60 km/h ke atas (0.28f di unit internal GTA SA)
    if (speed >= 0.28f)
    {
        int partsCount = 2;
        if (speed >= 0.55f) {
            partsCount = 5; // >115 km/h: hancur total (semua 5 bagian putus)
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

    hGTASA = aml->GetLib("libGTASA.so");
    if (!hGTASA) return;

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

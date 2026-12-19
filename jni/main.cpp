#include <mod/amlmod.h>
#include <mod/logger.h>
#include <cmath>
#include <cstdlib>
#include <ctime>

MYMOD(net.user.ramgore, RamGore, 1.4, Kamu)

struct CVector {
    float x, y, z;
};

// Antrean statis ringan (tanpa std::vector) untuk memutus bagian tubuh satu per frame
// agar tidak saling menimpa di slot tunggal ped + 0x75c!
struct LimbTask {
    void* ped;
    int bones[5];
    int totalParts;
    int currentIndex;
    float vx, vy;
};

#define MAX_TASKS 16
LimbTask g_Tasks[MAX_TASKS];

uintptr_t pGTASA = 0;
void* hGTASA = nullptr;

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

// Daftarkan NPC ke antrean pemutusan anggota tubuh bertahap per frame
void QueueDismemberment(void* ped, int partsCount, float vx, float vy)
{
    if (!IsPedValid(ped)) return;

    // Cek apakah NPC ini sudah ada di antrean
    for (int i = 0; MAX_TASKS > i; i++) {
        if (g_Tasks[i].ped == ped) return;
    }

    for (int i = 0; MAX_TASKS > i; i++) {
        if (g_Tasks[i].ped == nullptr) {
            int shuffled[5] = { 1, 2, 3, 4, 5 };
            for (int a = 4; a > 0; a--) {
                int b = rand() % (a + 1);
                int tmp = shuffled[a];
                shuffled[a] = shuffled[b];
                shuffled[b] = tmp;
            }

            g_Tasks[i].ped = ped;
            for (int k = 0; 5 > k; k++) g_Tasks[i].bones[k] = shuffled[k];
            g_Tasks[i].totalParts = (partsCount > 5) ? 5 : partsCount;
            g_Tasks[i].currentIndex = 0;
            g_Tasks[i].vx = vx;
            g_Tasks[i].vy = vy;
            break;
        }
    }
}

// Hook CPed::Render untuk mengeksekusi 1 bagian tubuh per frame tepat sebelum dirender!
DECL_HOOKv(PedRender, void* ped)
{
    if (ped && IsPedValid(ped) && RemoveBodyPart) {
        for (int i = 0; MAX_TASKS > i; i++) {
            if (g_Tasks[i].ped == ped) {
                if (g_Tasks[i].totalParts > g_Tasks[i].currentIndex) {
                    int boneId = g_Tasks[i].bones[g_Tasks[i].currentIndex];
                    g_Tasks[i].currentIndex++;

                    // Setel bagian tubuh ke slot 0x75c tepat sebelum CPed::Render menggambar ped!
                    RemoveBodyPart(ped, boneId, 0);

                    if (AddBlood && g_fx) {
                        CVector pedPos = GetEntityPos(ped);
                        pedPos.z += 0.45f;
                        CVector spreadDir = {
                            g_Tasks[i].vx * 0.6f,
                            g_Tasks[i].vy * 0.6f,
                            0.35f
                        };
                        AddBlood(g_fx, pedPos, spreadDir, 12, 1.0f);
                    }
                } else {
                    // Semua bagian tubuh selesai diputus, bersihkan antrean
                    g_Tasks[i].ped = nullptr;
                }
                break;
            }
        }
    }

    PedRender(ped);
}

DECL_HOOKv(ComputeDamageResponse, void* calc, void* ped, void* damageResponse, bool bSpeak)
{
    ComputeDamageResponse(calc, ped, damageResponse, bSpeak);

    if (!calc || !ped || !RemoveBodyPart) return;
    if (FindPlayerPed && ped == FindPlayerPed(-1)) return;

    int weaponType = *(int*)((uintptr_t)calc + 0x0C);
    void* damager = *(void**)((uintptr_t)calc + 0x00);
    if (!damager) return;

    uint8_t entityType = (*(uint8_t*)((uintptr_t)damager + 0x36)) & 0x07;
    if (weaponType != 51 && weaponType != 52 && entityType != 2) return;

    float vx = *(float*)((uintptr_t)damager + 0x44);
    float vy = *(float*)((uintptr_t)damager + 0x48);
    float vz = *(float*)((uintptr_t)damager + 0x4C);
    float speed = sqrtf(vx * vx + vy * vy + vz * vz);

    // Kecepatan 60 km/h ke atas (0.28f)
    if (speed >= 0.28f)
    {
        int partsCount = 2;
        if (speed >= 0.55f) partsCount = 5;
        else if (speed >= 0.40f) partsCount = 3 + (rand() % 2);
        else partsCount = 2 + (rand() % 2);

        QueueDismemberment(ped, partsCount, vx, vy);
    }
}

extern "C" void OnModLoad()
{
    srand(time(nullptr));

    hGTASA = aml->GetLibHandle("libGTASA.so");
    pGTASA = aml->GetLib("libGTASA.so");
    if (!pGTASA || !hGTASA) return;

    SET_TO(FindPlayerPed,  aml->GetSym(hGTASA, "_Z13FindPlayerPedi"));
    SET_TO(RemoveBodyPart, aml->GetSym(hGTASA, "_ZN4CPed14RemoveBodyPartEia"));
    SET_TO(AddBlood,       aml->GetSym(hGTASA, "_ZN4Fx_c8AddBloodER7CVectorS1_if"));
    SET_TO(g_fx,           aml->GetSym(hGTASA, "g_fx"));

    void* symDamageCalc = aml->GetSym(
        hGTASA,
        "_ZN28CPedDamageResponseCalculator21ComputeDamageResponseEP4CPedR18CPedDamageResponseb"
    );
    void* symPedRender = aml->GetSym(hGTASA, "_ZN4CPed6RenderEv");

    if (symDamageCalc && RemoveBodyPart) {
        HOOK(ComputeDamageResponse, symDamageCalc);
    }
    if (symPedRender) {
        HOOK(PedRender, symPedRender);
    }
}

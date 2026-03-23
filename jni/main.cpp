#include <jni.h>
#include <android/log.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <dlfcn.h>
#include <sys/mman.h>
#include <unistd.h>
#include <stdint.h>

#define TAG "NoTrees"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, TAG, __VA_ARGS__)

// CRenderer::AddEntityToRenderList(CEntity*, float)
#define OFF_ADD_ENTITY  0x410F98

static void writeLog(const char* msg) {
    FILE* f = fopen("/sdcard/notrees.log", "a");
    if (f) { fprintf(f, "%s\n", msg); fclose(f); }
    LOGI("%s", msg);
}

static uintptr_t getLibBase(const char* name) {
    FILE* f = fopen("/proc/self/maps", "r");
    if (!f) return 0;
    char line[512];
    uintptr_t base = (uintptr_t)-1;
    while (fgets(line, sizeof(line), f)) {
        if (!strstr(line, name)) continue;
        uintptr_t s = (uintptr_t)strtoul(line, nullptr, 16);
        if (s < base) base = s;
    }
    fclose(f);
    return (base == (uintptr_t)-1) ? 0 : base;
}

// ── Model ID range pohon di GTA SA ────────────────────────────
// Verified dari GTA SA model list
static bool isTreeModel(int modelId) {
    // Pohon besar (trees)
    if (modelId >= 600 && modelId <= 699) return true;
    if (modelId >= 720 && modelId <= 749) return true;
    // Palm trees
    if (modelId >= 750 && modelId <= 789) return true;
    // Small plants/bushes
    if (modelId >= 790 && modelId <= 799) return true;
    return false;
}

// ── Original + Hook ───────────────────────────────────────────
static void (*orig_AddEntity)(void* renderer, void* entity, float dist) = nullptr;

static int  g_logCount  = 0;
static bool g_logDone   = false;

static void hooked_AddEntity(void* renderer, void* entity, float dist) {
    if (entity) {
        // Coba beberapa offset untuk model ID
        short id1 = *(short*)((uintptr_t)entity + 0x22);
        short id2 = *(short*)((uintptr_t)entity + 0x58);
        short id3 = *(short*)((uintptr_t)entity + 0x08);

        // Log 200 model ID pertama untuk analisis
        if (!g_logDone && g_logCount < 200) {
            char buf[64];
            snprintf(buf, sizeof(buf), "[ID] +0x22=%d +0x58=%d +0x08=%d",
                id1, id2, id3);
            writeLog(buf);
            g_logCount++;
            if (g_logCount >= 200) {
                g_logDone = true;
                writeLog("[LOG] Selesai, cek notrees.log");
            }
        }

        if (isTreeModel(id1)) return;
    }
    orig_AddEntity(renderer, entity, dist);
}

// ── Trampoline yang benar ──────────────────────────────────────
// Simpan 8 bytes original, buat trampoline di allocated memory
static uint8_t origBytes[8];
static uint8_t trampolineBuf[16];

static bool hookFunction(uintptr_t addr, void* hookFn, void** origFn) {
    uintptr_t raw  = addr & ~1u;
    uintptr_t page = raw & ~((uintptr_t)(getpagesize()-1));

    // 1. Simpan original bytes
    memcpy(origBytes, (void*)raw, 8);

    // 2. Buat trampoline: original bytes + jump back
    // Alokasi memory executable
    void* tramp = mmap(nullptr, 32,
        PROT_READ|PROT_WRITE|PROT_EXEC,
        MAP_PRIVATE|MAP_ANONYMOUS, -1, 0);
    if (tramp == MAP_FAILED) return false;

    uint8_t* t = (uint8_t*)tramp;
    // Copy 8 bytes original
    memcpy(t, (void*)raw, 8);
    // LDR PC, [PC, #0] → jump ke raw+8
    uint32_t jumpBack[2];
    jumpBack[0] = 0xF000F8DF;
    jumpBack[1] = (uint32_t)(raw + 8) | 1u;
    memcpy(t + 8, jumpBack, 8);
    __builtin___clear_cache((char*)t, (char*)(t+16));

    *origFn = (void*)((uintptr_t)tramp | 1u);

    // 3. Patch fungsi asli dengan jump ke hook
    if (mprotect((void*)page, getpagesize()*2,
                 PROT_READ|PROT_WRITE|PROT_EXEC) != 0) return false;

    uint32_t patch[2];
    patch[0] = 0xF000F8DF;
    patch[1] = (uint32_t)(uintptr_t)hookFn | 0u;
    memcpy((void*)raw, patch, 8);
    __builtin___clear_cache((char*)raw, (char*)(raw+8));

    mprotect((void*)page, getpagesize()*2, PROT_READ|PROT_EXEC);
    return true;
}

// ── Init ──────────────────────────────────────────────────────
__attribute__((constructor))
static void onLoad() {
    writeLog("=== NoTrees START ===");

    uintptr_t base = 0;
    for (int i = 0; i < 50 && !base; i++) {
        base = getLibBase("libGTASA.so");
        if (!base) usleep(200000);
    }
    if (!base) { writeLog("[Init] libGTASA.so NOT FOUND!"); return; }

    char buf[128];
    snprintf(buf, sizeof(buf), "[Init] base = 0x%x", (unsigned)base);
    writeLog(buf);

    uintptr_t addr = base + OFF_ADD_ENTITY;
    if (hookFunction(addr | 1,
                     (void*)hooked_AddEntity,
                     (void**)&orig_AddEntity)) {
        writeLog("[Hook] AddEntityToRenderList OK");
    } else {
        writeLog("[Hook] AddEntityToRenderList FAILED");
    }

    writeLog("[Init] NoTrees siap!");
}

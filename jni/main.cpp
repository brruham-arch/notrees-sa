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

// ── Offset di libGTASA.so ─────────────────────────────────────
// CPlantMgr::Update — mengurus semua pohon/tanaman di dunia
#define OFF_PLANTMGR_UPDATE     0x2CE0B0  // size 324
// CPlantLocTri::Add — tambah lokasi pohon baru
#define OFF_PLANTLOCTRI_ADD     0x2CEB70  // size 796
// CGrassRenderer::FlushTriPlantBuffer — render rumput & pohon kecil
#define OFF_GRASSRENDER_FLUSH   0x2CD144  // size 80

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

// ── Patch: tulis instruksi "BX LR" (return immediately) ───────
// Thumb: BX LR = 0x70 0x47
// Ini membuat fungsi langsung return tanpa melakukan apapun
static bool patchReturnEarly(uintptr_t addr) {
    uintptr_t raw  = addr & ~1u;
    uintptr_t page = raw & ~((uintptr_t)(getpagesize()-1));

    if (mprotect((void*)page, getpagesize(),
                 PROT_READ|PROT_WRITE|PROT_EXEC) != 0) return false;

    // Thumb BX LR = 70 47
    ((uint8_t*)raw)[0] = 0x70;
    ((uint8_t*)raw)[1] = 0x47;

    __builtin___clear_cache((char*)raw, (char*)(raw+2));
    mprotect((void*)page, getpagesize(), PROT_READ|PROT_EXEC);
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
    snprintf(buf, sizeof(buf), "[Init] libGTASA base = 0x%x", (unsigned)base);
    writeLog(buf);

    // Patch 1: CPlantMgr::Update → return immediately
    // Ini menghentikan semua update pohon/tanaman
    uintptr_t addrUpdate = base + OFF_PLANTMGR_UPDATE;
    if (patchReturnEarly(addrUpdate | 1)) {
        writeLog("[Patch] CPlantMgr::Update → NOP OK");
    } else {
        writeLog("[Patch] CPlantMgr::Update FAILED");
    }

    // Patch 2: CPlantLocTri::Add → return immediately
    // Mencegah pohon baru ditambahkan ke dunia
    uintptr_t addrAdd = base + OFF_PLANTLOCTRI_ADD;
    if (patchReturnEarly(addrAdd | 1)) {
        writeLog("[Patch] CPlantLocTri::Add → NOP OK");
    } else {
        writeLog("[Patch] CPlantLocTri::Add FAILED");
    }

    // Patch 3: CGrassRenderer::FlushTriPlantBuffer → return immediately
    // Menghentikan render rumput dan pohon kecil
    uintptr_t addrFlush = base + OFF_GRASSRENDER_FLUSH;
    if (patchReturnEarly(addrFlush | 1)) {
        writeLog("[Patch] CGrassRenderer::Flush → NOP OK");
    } else {
        writeLog("[Patch] CGrassRenderer::Flush FAILED");
    }

    writeLog("[Init] NoTrees siap! Semua pohon & tanaman dihapus.");
    writeLog("[Info] Cek /sdcard/notrees.log");
}

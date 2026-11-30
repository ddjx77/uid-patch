#include <jni.h>
#include <string.h>
#include <dlfcn.h>
#include <unistd.h>
#include <stdint.h>
#include <sys/mman.h>
#include <pthread.h>
#include <android/log.h>
#include "zygisk.hpp"

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "rmcn_skin", __VA_ARGS__)

using zygisk::Api;
using zygisk::AppSpecializeArgs;

static const char* kPkg = "com.tencent.rmcn";

typedef void* (*fn_domain_get)();
typedef const void** (*fn_get_asm)(void*, size_t*);
typedef void* (*fn_asm_image)(const void*);
typedef size_t (*fn_img_class_count)(const void*);
typedef void* (*fn_img_class)(const void*, size_t);
typedef void* (*fn_class_method)(void*, const char*, int);
typedef void* (*fn_string_new)(const char*);

static fn_domain_get p_domain_get;
static fn_get_asm p_get_asm;
static fn_asm_image p_asm_image;
static fn_img_class_count p_img_count;
static fn_img_class p_img_class;
static fn_class_method p_class_method;
static fn_string_new p_string_new;

struct MethodInfo {
    void* methodPointer;
    void* invoker;
    char* name;
    void* klass;
};

typedef void* (*t_skin)(void*, void*, void*, void*);
static t_skin g_orig = nullptr;
static int g_hits = 0;
static const char* g_newpath = nullptr;

static void* hook_skin(void* self, void* a1, void* a2, void* a3)
{
    void* ret = g_orig(self, a1, a2, a3);
    g_hits++;
    if (g_hits <= 5) {
        LOG("GetPartSkinPath #%d ret=%p", g_hits, ret);
    }
    if (g_newpath && p_string_new) {
        return p_string_new(g_newpath);
    }
    return ret;
}

static void* worker(void*)
{
    void* h = dlopen("libil2cpp.so", RTLD_NOW);
    if (!h) { LOG("dlopen libil2cpp fail"); return nullptr; }

    p_domain_get    = (fn_domain_get)dlsym(h, "il2cpp_domain_get");
    p_get_asm       = (fn_get_asm)dlsym(h, "il2cpp_domain_get_assemblies");
    p_asm_image     = (fn_asm_image)dlsym(h, "il2cpp_assembly_get_image");
    p_img_count     = (fn_img_class_count)dlsym(h, "il2cpp_image_get_class_count");
    p_img_class     = (fn_img_class)dlsym(h, "il2cpp_image_get_class");
    p_class_method  = (fn_class_method)dlsym(h, "il2cpp_class_get_method_from_name");
    p_string_new    = (fn_string_new)dlsym(h, "il2cpp_string_new");

    if (!p_domain_get || !p_get_asm || !p_class_method) {
        LOG("dlsym partial fail");
        return nullptr;
    }
    LOG("il2cpp api ready");

    void* dom = nullptr;
    for (int i = 0; i < 900 && !(dom = p_domain_get()); i++) usleep(100000);
    if (!dom) { LOG("domain not ready"); return nullptr; }

    size_t n = 0;
    const void** asms = p_get_asm(dom, &n);
    LOG("assemblies = %zu", n);

    for (size_t i = 0; i < n; i++) {
        void* img = p_asm_image(asms[i]);
        if (!img) continue;
        size_t cc = p_img_count(img);
        for (size_t c = 0; c < cc; c++) {
            void* cls = p_img_class(img, c);
            if (!cls) continue;
            void* m = p_class_method(cls, "GetPartSkinPath", 3);
            if (!m) continue;

            MethodInfo* mi = (MethodInfo*)m;
            if (!mi->methodPointer) continue;

            LOG("found GetPartSkinPath at %p", mi->methodPointer);

            uintptr_t page = (uintptr_t)mi & ~0xFFF;
            if (mprotect((void*)page, 0x4000, PROT_READ | PROT_WRITE) != 0) {
                LOG("mprotect fail");
                return nullptr;
            }
            g_orig = (t_skin)mi->methodPointer;
            mi->methodPointer = (void*)hook_skin;
            mprotect((void*)page, 0x4000, PROT_READ);

            LOG("hook installed orig=%p", (void*)g_orig);
            return nullptr;
        }
    }
    LOG("GetPartSkinPath not found");
    return nullptr;
}

struct Mod : zygisk::ModuleBase {
    void onLoad(Api* api, JNIEnv* env) override { this->api = api; this->env = env; }
    void preAppSpecialize(AppSpecializeArgs* a) override {
        const char* p = env->GetStringUTFChars(a->nice_name, nullptr);
        is_tgt = p && strcmp(p, kPkg) == 0;
    }
    void postAppSpecialize(const AppSpecializeArgs*) override {
        if (!is_tgt) return;
        pthread_t t;
        pthread_create(&t, nullptr, worker, nullptr);
        pthread_detach(t);
    }
    Api* api = nullptr;
    JNIEnv* env = nullptr;
    bool is_tgt = false;
};

REGISTER_ZYGISK_MODULE(Mod)

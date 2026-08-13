#include <esp.h>
#include <layout.h>
#include <imports.h>
#include <jni.h>
#include "KittyMemory/KittyMemory.hpp"
#include "KittyMemory/MemoryPatch.hpp"

#include <telaonline.h>
class _BYTE; class _QWORD;
class _DWORD; class _WORD;
#define _QWORD long 
#define _DWORD long
#define _BYTE long 
#define _WORD long
#include <EGL/egl.h>

// Cache method pointer để tránh gọi Il2CppGetMethodOffset liên tục
static uintptr_t p_touchCountMethod = 0;
static uintptr_t p_getTouchMethod = 0;

// Struct tối giản chỉ để đọc tọa độ float (X, Y) an toàn trên ARM64
struct SafeTouchPosition {
    float x;
    float y;
};

EGLBoolean(*old_eglSwapBuffers)(EGLDisplay dpy, EGLSurface surface);
EGLBoolean hook_eglSwapBuffers(EGLDisplay dpy, EGLSurface surface) {
    eglQuerySurface(dpy, surface, EGL_WIDTH, &egl.width);
    eglQuerySurface(dpy, surface, EGL_HEIGHT, &egl.height);
    
    if (!egl.setup) {
        ImGui::CreateContext();
        SetupImgui(); 
        InitTexture();
        egl.setup = true;
    }

    ImGuiIO& io = ImGui::GetIO(); 
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplAndroid_NewFrame(egl.width, egl.height);
    ImGui::NewFrame();
    
    // ĐỌC CẢM ỨNG AN TOÀN CHO IMGUI
    if (p_touchCountMethod != 0) {
        typedef int (*fn_getTouchCount)();
        auto getTouchCount = (fn_getTouchCount)p_touchCountMethod;
        
        int touchCount = getTouchCount();
        if (touchCount > 0 && p_getTouchMethod != 0) {
            // Lấy dữ liệu Touch dạng Struct Fields từ Unity Input.GetTouch(0)
            typedef UnityEngine_Touch_Fields (*fn_getTouch)(int index);
            auto getTouch = (fn_getTouch)p_getTouchMethod;
            
            UnityEngine_Touch_Fields touch = getTouch(0);
            
            // Cập nhật vị trí con trỏ chuột ImGui chính xác theo tọa độ màn hình
            float reverseY = io.DisplaySize.y - touch.m_Position.fields.y;
            io.MousePos = ImVec2(touch.m_Position.fields.x, reverseY);
            io.MouseDown[0] = true;
        } else {
            io.MouseDown[0] = false;
        }
    }
    
    // Render Giao diện Menu
    menu(); 
    
    // Chỉ tính toán ESP và Aimbot khi thực sự ở trong trận
    void* currentMatch = Curent_Match();
    if (IsValidPointer(currentMatch)) {
        void* localPlayer = GetLocalPlayer(currentMatch);
        if (IsValidPointer(localPlayer)) {
            DrawESP(egl.width, egl.height); 
            Aimbott();
            AimCollider();
        }
    }
    
    ImGui::EndFrame();
    ImGui::Render(); 
    glViewport(0, 0, io.DisplaySize.x, io.DisplaySize.y);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
    return old_eglSwapBuffers(dpy, surface);
}

void *FreeFire(const char *) {
    // Chờ game & libil2cpp load xong
    while (AfindLibrary(OBFUSCATE("libil2cpp.so")) == 0) {
        sleep(2);
    }
    sleep(4); // Chờ 4s để IL2CPP sẵn sàng

    Il2CppAttach();

    // Cache sẵn địa chỉ 2 hàm lấy Input cảm ứng
    p_touchCountMethod = (uintptr_t)Il2CppGetMethodOffset(OBFUSCATE("UnityEngine.dll"), OBFUSCATE("UnityEngine"), OBFUSCATE("Input"), OBFUSCATE("get_touchCount"), 0);
    p_getTouchMethod = (uintptr_t)Il2CppGetMethodOffset(OBFUSCATE("UnityEngine.dll"), OBFUSCATE("UnityEngine"), OBFUSCATE("Input"), OBFUSCATE("GetTouch"), 1);

    void* libEGL = dlopen(OBFUSCATE("libEGL.so"), RTLD_NOW | RTLD_GLOBAL);
    if (libEGL) {
        void* eglSym = dlsym(libEGL, OBFUSCATE("eglSwapBuffers"));
        if (eglSym) {
            A64HookFunction(eglSym, (void *) hook_eglSwapBuffers, (void **) &old_eglSwapBuffers);
        }
    }
    
    // Hook NeedSendMessage an toàn
    uintptr_t needSendMsgAddr = offset_NeedSendMessage;
    if (needSendMsgAddr != 0) {
        A64HookFunction((void*)needSendMsgAddr, (void*)hook_NeedSendMessage, (void**)&orig_NeedSendMessage);
    }
    
    if (mlovinit()) {
        setShader(OBFUSCATE("_AlphaMask"));
        LogShaders(); 
        Wallhack();
    }

    return nullptr;
}

void *pLibRealUnity = 0;
typedef jint(JNICALL *CallJNI_OnLoad_t)(JavaVM *vm, void *reserved);
typedef void(JNICALL *CallJNI_OnUnload_t)(JavaVM *vm, void *reserved);
CallJNI_OnLoad_t RealJNIOnLoad = 0; CallJNI_OnUnload_t RealJNIOnUnload = 0;

JNIEXPORT jint JNICALL CallJNIOL(JavaVM *vm, void *reserved) {
    if (!pLibRealUnity)
        pLibRealUnity = dlopen(OBFUSCATE("libmainn.so"), RTLD_NOW);
    if (!RealJNIOnLoad && pLibRealUnity)
        RealJNIOnLoad = reinterpret_cast<CallJNI_OnLoad_t>(dlsym(pLibRealUnity, OBFUSCATE("JNI_OnLoad")));
    return RealJNIOnLoad ? RealJNIOnLoad(vm, reserved) : JNI_VERSION_1_6;
}

JNIEXPORT void JNICALL CallJNIUL(JavaVM *vm, void *reserved) {
    if (!pLibRealUnity)
        pLibRealUnity = dlopen(OBFUSCATE("libmainn.so"), RTLD_NOW);
    if (!RealJNIOnUnload && pLibRealUnity)
        RealJNIOnUnload = reinterpret_cast<CallJNI_OnUnload_t>(dlsym(pLibRealUnity, OBFUSCATE("JNI_OnUnload")));
    if (RealJNIOnUnload)
        RealJNIOnUnload(vm, reserved);
}

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM *vm, void *reserved) {
    jvm = vm;
    return JNI_VERSION_1_6;
}

JNIEXPORT void JNICALL JNI_OnUnload(JavaVM *vm, void *reserved) {
    CallJNIUL(vm, reserved);
}

__attribute__((constructor))
void lib_main() {
    std::thread(FreeFire, nullptr).detach();
}

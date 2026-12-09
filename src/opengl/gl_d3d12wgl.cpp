#include "opengl.h"

// Your D3D12 wrapper exports
extern bool QD3D12_InitForQuakeWindow(struct QD3D12Window* window, HWND hwnd, int width, int height, bool fastPath);
extern void QD3D12_ShutdownForQuake(void);
extern void QD3D12_BeginFrame();
void APIENTRY glSelectTextureSGIS(GLenum texture);
void APIENTRY glMTexCoord2fSGIS(GLenum texture, GLfloat s, GLfloat t);
void APIENTRY glActiveTextureARB(GLenum texture);
void APIENTRY glMultiTexCoord2fARB(GLenum texture, GLfloat s, GLfloat t);
void QD3D12_Resize();

void QD3D12_WaitForGPU_External();
void QD3D12_EndFrame();
void QD3D12_CollectRetiredResources();

// Existing GL wrapper function from your compatibility layer
void APIENTRY glBindTexture(unsigned int target, unsigned int texture);

void QD3D12_SetCurrentWindow(struct QD3D12Window* window);

struct QD3D12FakeContext
{
    HDC   dc;
    HWND  hwnd;
    bool  initialized;
    struct QD3D12Window* window;
};

static QD3D12FakeContext* g_currentContext = nullptr;
static HDC                g_currentDC = nullptr;
static unsigned           g_initializedContextCount = 0;

struct QD3D12Window* AllocD3D12Window();
void FreeD3D12Window(struct QD3D12Window* wnd);

static void QD3D12_GetClientSize(HWND hwnd, int& w, int& h)
{
    RECT rc = {};
    GetClientRect(hwnd, &rc);
    w = rc.right - rc.left;
    h = rc.bottom - rc.top;

    if (w <= 0) w = 640;
    if (h <= 0) h = 480;
}

QD3D12_HGLRC WINAPI qd3d12_wglCreateContext(HDC hdc)
{
    if (!hdc)
        return nullptr;

    HWND hwnd = WindowFromDC(hdc);
    if (!hwnd)
        return nullptr;

    QD3D12FakeContext* ctx = new QD3D12FakeContext();
    ctx->dc = hdc;
    ctx->hwnd = hwnd;
    ctx->initialized = false;
    ctx->window = AllocD3D12Window();
    return (QD3D12_HGLRC)ctx;
}

BOOL WINAPI qd3d12_wglMakeCurrent(HDC hdc, QD3D12_HGLRC hglrc)
{
    if (!hdc && !hglrc)
    {
        QD3D12_SetCurrentWindow(nullptr);
        g_currentDC = nullptr;
        g_currentContext = nullptr;
        return TRUE;
    }
    if (!hdc || !hglrc)
        return FALSE;

    QD3D12FakeContext* ctx = (QD3D12FakeContext*)hglrc;

    if (!ctx->initialized)
    {
        int width, height;
        QD3D12_GetClientSize(ctx->hwnd, width, height);
        const bool reuseDevice = g_initializedContextCount != 0;
        QD3D12_SetCurrentWindow(nullptr);
        if (!QD3D12_InitForQuakeWindow(ctx->window, ctx->hwnd, width, height, reuseDevice) ||
            (!reuseDevice && (!glRaytracingInit() || !glRaytracingLightingInit())))
        {
            if (!reuseDevice)
                QD3D12_ShutdownForQuake();
            QD3D12_SetCurrentWindow(g_currentContext ? g_currentContext->window : nullptr);
            return FALSE;
        }
        ++g_initializedContextCount;
        ctx->initialized = true;
    }
    else if (ctx == g_currentContext)
    {
        QD3D12_EndFrame();
    }

    ctx->dc = hdc;
    g_currentDC = hdc;
    g_currentContext = ctx;
    QD3D12_SetCurrentWindow(ctx->window);
    QD3D12_Resize();
    QD3D12_BeginFrame();
    QD3D12_CollectRetiredResources();
    return TRUE;
}

HDC WINAPI qd3d12_wglGetCurrentDC(void)
{
    return g_currentDC;
}

QD3D12_HGLRC WINAPI qd3d12_wglGetCurrentContext(void)
{
    return (QD3D12_HGLRC)g_currentContext;
}

BOOL WINAPI qd3d12_wglDeleteContext(QD3D12_HGLRC hglrc)
{
    if (!hglrc)
        return FALSE;

    QD3D12FakeContext* ctx = (QD3D12FakeContext*)hglrc;

    if (ctx == g_currentContext)
        qd3d12_wglMakeCurrent(nullptr, nullptr);

    if (ctx->initialized)
    {
        if (--g_initializedContextCount == 0)
            QD3D12_ShutdownForQuake();
        else
            QD3D12_WaitForGPU_External();
    }

    FreeD3D12Window(ctx->window);

    delete ctx;
    return TRUE;
}

void APIENTRY glBindTextureEXT(unsigned int target, unsigned int texture)
{
    glBindTexture(target, texture);
}

int WINAPI qd3d12_wglDescribePixelFormat(HDC hdc, int iPixelFormat, UINT nBytes, LPPIXELFORMATDESCRIPTOR ppfd) {
    return DescribePixelFormat(hdc, iPixelFormat, nBytes, ppfd);
}

BOOL WINAPI qd3d12_wglSetPixelFormat(HDC hdc, int format, const PIXELFORMATDESCRIPTOR* ppfd) {
    return 0;
}

extern void QD3D12_SetPresentSyncInterval(UINT interval);
BOOL WINAPI qd3d12_wglSwapIntervalEXT(int interval) {
    if (interval < 0 || interval > 4) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return FALSE;
    }
    QD3D12_SetPresentSyncInterval(static_cast<UINT>(interval));
    return TRUE;
}

BOOL WINAPI qd3d12_wglGetDeviceGammaRamp3DFX(HDC hdc, LPVOID ramp) {
    return FALSE;
}

BOOL WINAPI qd3d12_wglSetDeviceGammaRamp3DFX(HDC hdc, LPVOID ramp) {
    return FALSE;
}

__declspec(dllexport) BOOL  WINAPI wglUseFontBitmapsA(HDC, DWORD, DWORD, DWORD) { return FALSE; }
 __declspec(dllexport) BOOL  WINAPI wglUseFontBitmapsW(HDC, DWORD, DWORD, DWORD) { return FALSE; }
#include "hal/epfb_display.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QImage>
#include <QRect>

#include <dlfcn.h>

#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>

namespace nib {
namespace {

// ---------------------------------------------------------------------------
// Observing the engine's framebuffer.
//
// libqsgepaper imports QImage(uchar*, int, int, qsizetype, Format, cleanup, void*)
// from Qt6Gui (3.29.1.0: `U _ZN6QImageC1EPhiixNS_6FormatEPFvPvES2_@Qt_6`).
// The executable defines the same symbols, so the dynamic linker binds the
// engine's calls to us (CMake exports them explicitly). We record the
// arguments, then forward to Qt's real constructor found with RTLD_NEXT.
// ---------------------------------------------------------------------------

using Cleanup = void (*)(void*);
using ImageCtor = void (*)(QImage*, uchar*, int, int, qsizetype, QImage::Format, Cleanup, void*);

struct ObservedImage {
    uchar* pixels;
    int width, height;
    qsizetype stride;
    QImage::Format format;
};

std::mutex g_observedMutex;
std::vector<ObservedImage> g_observed;
bool g_observing = false;  // guarded by g_observedMutex

ImageCtor realCtor(const char* mangled) {
    auto fn = reinterpret_cast<ImageCtor>(dlsym(RTLD_NEXT, mangled));
    if (!fn) {
        std::fprintf(stderr, "nib: cannot find Qt's %s: %s\n", mangled, dlerror());
        std::abort();  // continuing would leave a QImage unconstructed
    }
    return fn;
}

void observe(uchar* pixels, int w, int h, qsizetype stride, QImage::Format f) {
    std::lock_guard lock(g_observedMutex);
    if (g_observing) g_observed.push_back({pixels, w, h, stride, f});
}

} // namespace
} // namespace nib

// Complete-object and base-object constructors; a build may bind either.
extern "C" void nib_qimage_c1(QImage* self, uchar* px, int w, int h, qsizetype stride, QImage::Format f,
                              nib::Cleanup cleanup, void* info) asm("_ZN6QImageC1EPhiixNS_6FormatEPFvPvES2_");
extern "C" void nib_qimage_c1(QImage* self, uchar* px, int w, int h, qsizetype stride, QImage::Format f,
                              nib::Cleanup cleanup, void* info) {
    static const nib::ImageCtor real = nib::realCtor("_ZN6QImageC1EPhiixNS_6FormatEPFvPvES2_");
    real(self, px, w, h, stride, f, cleanup, info);
    nib::observe(px, w, h, stride, f);
}

extern "C" void nib_qimage_c2(QImage* self, uchar* px, int w, int h, qsizetype stride, QImage::Format f,
                              nib::Cleanup cleanup, void* info) asm("_ZN6QImageC2EPhiixNS_6FormatEPFvPvES2_");
extern "C" void nib_qimage_c2(QImage* self, uchar* px, int w, int h, qsizetype stride, QImage::Format f,
                              nib::Cleanup cleanup, void* info) {
    static const nib::ImageCtor real = nib::realCtor("_ZN6QImageC2EPhiixNS_6FormatEPFvPvES2_");
    real(self, px, w, h, stride, f, cleanup, info);
    nib::observe(px, w, h, stride, f);
}

namespace nib {
namespace {

// ---------------------------------------------------------------------------
// The engine's entry points, by exact mangled name.
//
// EPScreenMode (epfb-re epframebuffer.h, 3.28): Pen 0, Mono 1, Animation 2,
// UI 3, Content 4, Sleep 5. UpdateFlag: CompleteRefresh 1.
// EPContentType (<= 3.27 only; quill): Mono 0, Color 1.
//
// Both swapBuffers shapes are non-static members, so the instance comes
// first. QRect is a 16-byte trivially copyable class and the enum and QFlags
// arguments are 4-byte scalars, so these plain prototypes match the AArch64
// calling convention; quill PR #5 calls them the same way on 3.27 and 3.28.
// The return value is not used.
// ---------------------------------------------------------------------------

constexpr const char* kInstance = "_ZN13EPFramebuffer8instanceEv";
constexpr const char* kSwapModeOnly =  // >= 3.28, present in the 3.29.1.0 SDK
    "_ZN13EPFramebuffer11swapBuffersE5QRect12EPScreenMode6QFlagsINS_10UpdateFlagEE";
constexpr const char* kSwapWithContent =  // <= 3.27
    "_ZN13EPFramebuffer11swapBuffersE5QRect13EPContentType12EPScreenMode6QFlagsINS_10UpdateFlagEE";

using InstanceFn = void* (*)();
using SwapModeOnlyFn = unsigned long (*)(void*, QRect, int mode, int flags);
using SwapWithContentFn = unsigned long (*)(void*, QRect, int content, int mode, int flags);

enum ScreenMode { kPen = 0, kMono = 1, kAnimation = 2, kUI = 3, kContent = 4 };
constexpr int kCompleteRefresh = 1;
enum ContentType { kMonoContent = 0, kColorContent = 1 };

struct Engine {
    void* instance = nullptr;
    SwapModeOnlyFn swapModeOnly = nullptr;
    SwapWithContentFn swapWithContent = nullptr;
};
Engine g_engine;

ScreenMode screenModeFor(Refresh r) {
    switch (r) {
    case Refresh::Pen: return kPen;
    case Refresh::Mono: return kMono;
    case Refresh::Animation: return kAnimation;
    case Refresh::UI: return kUI;
    case Refresh::Content:
    case Refresh::Full: return kContent;
    }
    return kContent;
}

bool resolveSwap() {
    g_engine.swapModeOnly = reinterpret_cast<SwapModeOnlyFn>(dlsym(RTLD_DEFAULT, kSwapModeOnly));
    if (!g_engine.swapModeOnly)
        g_engine.swapWithContent = reinterpret_cast<SwapWithContentFn>(dlsym(RTLD_DEFAULT, kSwapWithContent));
    return g_engine.swapModeOnly || g_engine.swapWithContent;
}

} // namespace

std::unique_ptr<EpfbDisplay> EpfbDisplay::open(std::string* error) {
    auto failed = [&](std::string message) {
        if (error) *error = std::move(message);
        return std::unique_ptr<EpfbDisplay>{};
    };

    // 1. The engine expects a Qt application. It is never destroyed: the engine
    //    has no shutdown call and its threads may still use Qt state at exit.
    if (!QCoreApplication::instance()) {
        static int argc = 1;
        static char name[] = "nib";
        static char* argv[] = {name, nullptr};
        new QCoreApplication(argc, argv);
    }

    if (!resolveSwap())
        return failed("libqsgepaper has no known EPFramebuffer::swapBuffers; this OS version is not supported");
    const auto instanceFn = reinterpret_cast<InstanceFn>(dlsym(RTLD_DEFAULT, kInstance));
    if (!instanceFn) return failed("libqsgepaper has no EPFramebuffer::instance()");

    // 2. Build the engine while watching which images it allocates.
    {
        std::lock_guard lock(g_observedMutex);
        g_observed.clear();
        g_observing = true;
    }
    g_engine.instance = instanceFn();
    std::vector<ObservedImage> images;
    {
        std::lock_guard lock(g_observedMutex);
        g_observing = false;
        images.swap(g_observed);
    }
    if (!g_engine.instance) return failed("EPFramebuffer::instance() returned null");

    // Keep RGB32 images with a sane stride. On OS 3.27/3.28 exactly one
    // exists: 1620x2160, stride 6528 (quill device test; framebuffer-spy).
    std::vector<ObservedImage> rgb32;
    for (const ObservedImage& im : images)
        if (im.pixels && im.format == QImage::Format_RGB32 && im.width > 0 && im.height > 0 &&
            im.stride >= qsizetype(im.width) * 4)
            rgb32.push_back(im);

    std::size_t choice = 0;
    if (const char* forced = std::getenv("NIB_EPFB_BUFFER_INDEX")) {
        choice = std::strtoul(forced, nullptr, 10);
    } else if (rgb32.size() != 1) {
        std::string list;
        for (std::size_t i = 0; i < images.size(); ++i)
            list += "\n  " + std::to_string(i) + ": " + std::to_string(images[i].width) + "x" +
                    std::to_string(images[i].height) + " stride " + std::to_string(images[i].stride) +
                    " format " + std::to_string(int(images[i].format));
        return failed("expected one RGB32 framebuffer, saw " + std::to_string(rgb32.size()) +
                      "; all images the engine built:" + list +
                      "\nset NIB_EPFB_BUFFER_INDEX to pick among the RGB32 ones");
    }
    if (choice >= rgb32.size()) return failed("NIB_EPFB_BUFFER_INDEX out of range");

    const ObservedImage& fb = rgb32[choice];
    std::unique_ptr<EpfbDisplay> d(new EpfbDisplay);
    d->canvas_ = Canvas(reinterpret_cast<std::uint32_t*>(fb.pixels), {fb.width, fb.height},
                        static_cast<std::size_t>(fb.stride));
    return d;
}

void EpfbDisplay::present(const Rect& area, Refresh mode) {
    const Rect r = area.intersected(canvas_.bounds());
    if (r.empty()) return;
    const QRect qr(r.x0, r.y0, r.width(), r.height());
    const int flags = mode == Refresh::Full ? kCompleteRefresh : 0;
    const int screenMode = screenModeFor(mode);
    if (g_engine.swapModeOnly) {
        g_engine.swapModeOnly(g_engine.instance, qr, screenMode, flags);
    } else {
        const int content = (mode == Refresh::Pen || mode == Refresh::Mono) ? kMonoContent : kColorContent;
        g_engine.swapWithContent(g_engine.instance, qr, content, screenMode, flags);
    }
}

void EpfbDisplay::pump() { QCoreApplication::processEvents(QEventLoop::AllEvents, 0); }

const char* EpfbDisplay::abiName() const { return g_engine.swapModeOnly ? "3.28+" : "<=3.27"; }

} // namespace nib

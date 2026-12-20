// MythTV
#include "libmythbase/mythlogging.h"
#include "mythrenderopengl.h"
#include "mythegl.h"

#define LOC QString("EGL: ")

#if CONFIG_EGL
#include <EGL/egl.h>
#include <EGL/eglext.h>
#endif

#ifndef EGL_EXT_platform_device
#define EGL_PLATFORM_DEVICE_EXT  0x313F
#endif

#ifndef EGL_EXT_platform_wayland
#define EGL_PLATFORM_WAYLAND_EXT 0x31D8
#endif

#ifndef EGL_EXT_pixel_format_float
#define EGL_COLOR_COMPONENT_TYPE_EXT       0x3339
#define EGL_COLOR_COMPONENT_TYPE_FIXED_EXT 0x333A
#endif

#ifndef EGL_EXT_platform_x11
#define EGL_PLATFORM_X11_EXT     0x31D5
#endif

MythEGL::MythEGL([[maybe_unused]] MythRenderOpenGL* Context)
#if CONFIG_EGL
  : m_context(Context)
#endif
{
}

bool MythEGL::IsEGL()
{
    return InitEGL();
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
bool MythEGL::InitEGL(void)
{
    // N.B. Strictly speaking this reports both whether EGL is in use and whether
    // EGL_KHR_image functionality is present - which is currently the only thing
    // we are interested in.
#if CONFIG_EGL
    if (m_eglImageTargetTexture2DOES && m_eglCreateImageKHR && m_eglDestroyImageKHR && m_eglDisplay)
        return true;

    if (!m_context)
        return false;

    OpenGLLocker locker(m_context);
    m_eglDisplay = eglGetCurrentDisplay();
    if (!m_eglDisplay)
        return false;

    m_eglImageTargetTexture2DOES = reinterpret_cast<MYTH_EGLIMAGETARGET>(eglGetProcAddress("glEGLImageTargetTexture2DOES"));
    m_eglCreateImageKHR          = reinterpret_cast<MYTH_EGLCREATEIMAGE>(eglGetProcAddress("eglCreateImageKHR"));
    m_eglDestroyImageKHR         = reinterpret_cast<MYTH_EGLDESTROYIMAGE>(eglGetProcAddress("eglDestroyImageKHR"));

    if (m_eglCreateImageKHR && m_eglDestroyImageKHR && m_eglImageTargetTexture2DOES)
        return true;

    LOG(VB_GENERAL, LOG_ERR, LOC + "Failed to resolve EGL functions");
#endif
    return false;
}

// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
bool MythEGL::HasEGLExtension([[maybe_unused]] const QString& Extension)
{
#if CONFIG_EGL
    OpenGLLocker locker(m_context);
    if (m_eglDisplay)
    {
        QByteArray extensions = QByteArray(eglQueryString(m_eglDisplay, EGL_EXTENSIONS));
        return extensions.contains(Extension.data()->toLatin1());
    }
#endif
    return false;
}

void* MythEGL::GetEGLDisplay(void)
{
    return m_eglDisplay;
}

QString MythEGL::GetEGLVendor(void)
{
#if CONFIG_EGL
    auto CheckDisplay = [](EGLDisplay EglDisplay)
    {
        if (EglDisplay == EGL_NO_DISPLAY)
            return QString();
        int major = 1;
        int minor = 4;
        if (!eglInitialize(EglDisplay, &major, &minor))
            return QString();
        QString vendor  = eglQueryString(EglDisplay, EGL_VENDOR);
        QString apis    = eglQueryString(EglDisplay, EGL_CLIENT_APIS);
        QString version = eglQueryString(EglDisplay, EGL_VERSION);
        eglTerminate(EglDisplay);
        if (!apis.contains("opengl", Qt::CaseInsensitive) || (major < 1 || minor < 2))
            return QString();
        return QString("%1, %2").arg(vendor, version);
    };

    QString extensions = eglQueryString(EGL_NO_DISPLAY, EGL_EXTENSIONS);
    if (extensions.contains("EGL_EXT_platform_base"))
    {
        QString vendor;
        auto getdisp =
            reinterpret_cast<MYTH_EGLGETPLATFORMDISPLAY>(eglGetProcAddress("eglGetPlatformDisplay"));
        if (getdisp && extensions.contains("platform_x11"))
        {
            vendor = CheckDisplay(getdisp(EGL_PLATFORM_X11_EXT, EGL_DEFAULT_DISPLAY, nullptr));
            if (!vendor.isEmpty())
                return vendor;
        }
        if (getdisp && extensions.contains("platform_wayland"))
        {
            vendor = CheckDisplay(getdisp(EGL_PLATFORM_WAYLAND_EXT, EGL_DEFAULT_DISPLAY, nullptr));
            if (!vendor.isEmpty())
                return vendor;
        }
        if (getdisp && extensions.contains("platform_device"))
        {
            vendor = CheckDisplay(getdisp(EGL_PLATFORM_DEVICE_EXT, EGL_DEFAULT_DISPLAY, nullptr));
            if (!vendor.isEmpty())
                return vendor;
        }
    }

    return CheckDisplay(eglGetDisplay(EGL_DEFAULT_DISPLAY));
#else
    return {};
#endif
}

bool MythEGL::SupportsWayland10Bit(void)
{
#if CONFIG_EGL
    // Only probe when running in a Wayland session
    if (qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY"))
        return false;

    const QString clientExts = eglQueryString(EGL_NO_DISPLAY,
                                              EGL_EXTENSIONS);
    auto getdisp = reinterpret_cast<MYTH_EGLGETPLATFORMDISPLAY>(
        eglGetProcAddress("eglGetPlatformDisplay"));
    if (!getdisp || !clientExts.contains("platform_wayland"))
        return false;

    EGLDisplay dpy = getdisp(EGL_PLATFORM_WAYLAND_EXT, EGL_DEFAULT_DISPLAY, nullptr);
    if (dpy == EGL_NO_DISPLAY)
        return false;

    int major = 1;
    int minor = 4;
    if (!eglInitialize(dpy, &major, &minor))
        return false;

    const QString dpyExts = eglQueryString(dpy, EGL_EXTENSIONS);
    std::vector<EGLint> attribs = {
        EGL_SURFACE_TYPE,    EGL_WINDOW_BIT,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
        EGL_RED_SIZE,        10,
        EGL_GREEN_SIZE,      10,
        EGL_BLUE_SIZE,       10,
        EGL_ALPHA_SIZE,      2,
    };

    // Match Qt's q_configFromGLFormat behavior: filter out 16-bit float configs
    if (dpyExts.contains("EGL_EXT_pixel_format_float"))
    {
        attribs.push_back(EGL_COLOR_COMPONENT_TYPE_EXT);
        attribs.push_back(EGL_COLOR_COMPONENT_TYPE_FIXED_EXT);
    }
    attribs.push_back(EGL_NONE);

    std::array<EGLConfig, 32> cfgs {};
    EGLint numConfigs = 0;
    bool found10Bit = false;

    if (eglChooseConfig(dpy, attribs.data(), cfgs.data(),
                        static_cast<EGLint>(cfgs.size()), &numConfigs) == EGL_TRUE)
    {
        for (EGLint i = 0; i < numConfigs; ++i)
        {
            EGLint r = 0;
            EGLint g = 0;
            EGLint b = 0;
            EGLint a = 0;
            eglGetConfigAttrib(dpy, cfgs[i], EGL_RED_SIZE,   &r);
            eglGetConfigAttrib(dpy, cfgs[i], EGL_GREEN_SIZE, &g);
            eglGetConfigAttrib(dpy, cfgs[i], EGL_BLUE_SIZE,  &b);
            eglGetConfigAttrib(dpy, cfgs[i], EGL_ALPHA_SIZE, &a);
            if (r == 10 && g == 10 && b == 10 && a >= 2)
            {
                found10Bit = true;
                break;
            }
        }
    }

    eglTerminate(dpy);
    return found10Bit;
#else
    return false;
#endif
}

qint32 MythEGL::GetEGLError(void)
{
#if CONFIG_EGL
    return static_cast<qint32>(eglGetError());
#else
    return 0; // EGL_FALSE
#endif
}

void MythEGL::eglImageTargetTexture2DOES(GLenum Target, void *Image)
{
    if (m_eglImageTargetTexture2DOES)
        m_eglImageTargetTexture2DOES(Target, Image);
}

void* MythEGL::eglCreateImageKHR(void *Disp, void *Context, unsigned int Target,
                                 void *Buffer, const int32_t *Attributes)
{
    if (m_eglCreateImageKHR)
        return m_eglCreateImageKHR(Disp, Context, Target, Buffer, Attributes);
    return nullptr;
}

void MythEGL::eglDestroyImageKHR(void *Disp, void *Image)
{
    if (m_eglDestroyImageKHR)
        m_eglDestroyImageKHR(Disp, Image);
}

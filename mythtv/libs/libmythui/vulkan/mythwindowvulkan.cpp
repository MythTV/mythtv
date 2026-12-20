// Qt
#include <QGuiApplication>
#include <QPlatformSurfaceEvent>

// MythTV
#include "libmythbase/mythconfig.h"
#include "libmythbase/mythlogging.h"
#include "mythmainwindow.h"
#include "mythpaintergpu.h"
#include "vulkan/mythrendervulkan.h"
#include "vulkan/mythwindowvulkan.h"

#if CONFIG_QTPRIVATEHEADERS
#include <qpa/qplatformnativeinterface.h>
#endif

#define LOC QString("VulkanWindow: ")

MythWindowVulkan::MythWindowVulkan(MythRenderVulkan *Render)
  : m_render(Render)
{
    QVector<VkFormat> formats = {
        VK_FORMAT_A2B10G10R10_UNORM_PACK32,
        VK_FORMAT_A2R10G10B10_UNORM_PACK32,
        VK_FORMAT_B8G8R8A8_UNORM,
        VK_FORMAT_B8G8R8A8_SRGB,
    };
    setPreferredColorFormats(formats);

    // Enable dubug markers as appropriate
    // Note: These will only work when run *from* a debugger (e.g. renderdoc)
    if (VERBOSE_LEVEL_CHECK(VB_GPU, LOG_INFO))
        setDeviceExtensions(QByteArrayList() << VK_EXT_DEBUG_MARKER_EXTENSION_NAME);
}

MythWindowVulkan::~MythWindowVulkan() = default;

QVulkanWindowRenderer* MythWindowVulkan::createRenderer(void)
{
    return m_render;
}

/*! \brief Override QVulkanWindow::event method
*/
bool MythWindowVulkan::event(QEvent* Event)
{
    if (Event->type() == QEvent::PlatformSurface)
    {
        // Track native surface teardown so queued UpdateRequest events
        // cannot call into QVulkanWindow::beginFrame() after destruction.
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast)
        auto* surfEvent = static_cast<QPlatformSurfaceEvent*>(Event);
        if (surfEvent->surfaceEventType() ==
            QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed)
        {
            m_surfaceDestroyed = true;
        }
        else if (surfEvent->surfaceEventType() ==
                 QPlatformSurfaceEvent::SurfaceCreated)
        {
            m_surfaceDestroyed = false;
        }
    }
    else if (Event->type() == QEvent::UpdateRequest)
    {
        if (m_surfaceDestroyed || !isVisible() || !isExposed() ||
            !vulkanInstance() || !vulkanInstance()->isValid() ||
            QVulkanInstance::surfaceForWindow(this) == VK_NULL_HANDLE)
        {
            return QWindow::event(Event); // NOLINT(bugprone-parent-virtual-call)
        }

#if CONFIG_QTPRIVATEHEADERS
        // On Wayland, hiding a window destroys its wl_surface synchronously
        // without necessarily firing SurfaceAboutToBeDestroyed; verify the
        // native wl_surface is still alive before QVulkanWindow queries it.
        static const bool kIsWayland =
            QGuiApplication::platformName().contains("wayland",
                                                     Qt::CaseInsensitive);
        if (kIsWayland)
        {
            auto* native = QGuiApplication::platformNativeInterface();
            if (!native ||
                native->nativeResourceForWindow("surface", this) == nullptr)
            {
                return QWindow::event(Event); // NOLINT(bugprone-parent-virtual-call)
            }
        }
#endif

        if (m_render && !m_render->GetFrameExpected())
        {
            if (swapChainImageSize().isEmpty())
                return QVulkanWindow::event(Event);

            // If the UI painter owns the framebuffer (no active video
            // player), allow QVulkanWindow to process the
            // UpdateRequest—startNextFrame() will synchronously
            // render the UI via MythMainWindow::Draw().
            if (HasMythMainWindow())
            {
                auto* mainWin = MythMainWindow::getMainWindow();
                auto* painter =
                    dynamic_cast<MythPainterGPU*>(mainWin->GetPainter());
                if (painter &&
                    painter->GetViewControl().testFlag(MythPainterGPU::Framebuffer))
                {
                    return QVulkanWindow::event(Event);
                }
            }

            LOG(VB_GENERAL, LOG_INFO, LOC +
                "Ignoring spontaneous update request during video playback");
            return QWindow::event(Event); // NOLINT(bugprone-parent-virtual-call)
        }
    }

    return QVulkanWindow::event(Event);
}

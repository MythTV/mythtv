// Qt
#include <QLoggingCategory>
#include <QResizeEvent>

// MythTV
#include "libmythbase/mythlogging.h"
#include "mythmainwindow.h"
#include "vulkan/mythrendervulkan.h"
#include "vulkan/mythwindowvulkan.h"
#include "vulkan/mythpainterwindowvulkan.h"

#define LOC QString("VulkanPaintWin: ")

MythPainterWindowVulkan::MythPainterWindowVulkan(MythMainWindow* MainWindow)
    : MythPainterWindow(MainWindow)
    , m_parent(MainWindow)
    , m_vulkan(new QVulkanInstance())
{
    // Configure the Vulkan instance API version and required extensions. The
    // instance must outlive the QVulkanWindow.
    m_vulkan->setApiVersion(QVersionNumber(1, 3));
    m_vulkan->setExtensions(
        QByteArrayList() << VK_KHR_GET_PHYSICAL_DEVICE_PROPERTIES_2_EXTENSION_NAME
                         << VK_EXT_DEBUG_UTILS_EXTENSION_NAME);

    // Enable Vulkan validation layers and Qt internal Vulkan logging
    // when verbose GPU debugging (-v gpu) is requested.
    if (VERBOSE_LEVEL_CHECK(VB_GPU, LOG_DEBUG))
    {
#ifndef Q_OS_ANDROID
        m_vulkan->setLayers(QByteArrayList()
                            << "VK_LAYER_KHRONOS_validation");
#else
        m_vulkan->setLayers(
            QByteArrayList()
            << "VK_LAYER_GOOGLE_threading"
            << "VK_LAYER_LUNARG_parameter_validation"
            << "VK_LAYER_LUNARG_object_tracker"
            << "VK_LAYER_LUNARG_core_validation" << "VK_LAYER_LUNARG_image"
            << "VK_LAYER_LUNARG_swapchain" << "VK_LAYER_GOOGLE_unique_objects");
#endif
        QLoggingCategory::setFilterRules(QStringLiteral("qt.vulkan=true"));
    }

    // Attempt to initialize the underlying Vulkan instance.
    if (!m_vulkan->create())
    {
        LOG(VB_GENERAL, LOG_ERR,
            LOC + QString("Failed to create Vulkan instance (%1)")
                      .arg(m_vulkan->errorCode()));
        return;
    }

    // Create the MythRenderVulkan device manager.
    auto* render = new MythRenderVulkan();
    m_render = render;

    // Create the QVulkanWindow surface and mark it transparent for input so
    // mouse clicks and window-activation events pass directly through to
    // MythMainWindow instead of being swallowed by the native subwindow.
    m_window = new MythWindowVulkan(render);
    m_window->setFlag(Qt::WindowTransparentForInput, true);
    m_window->setVulkanInstance(m_vulkan);
    render->SetVulkanWindow(m_window);
    m_window->resize(this->size());

    // Wrap the QVulkanWindow inside a QWidget container and prevent
    // the container from stealing keyboard/mouse focus from
    // MythMainWindow.
    m_wrapper = QWidget::createWindowContainer(m_window, this);
    m_wrapper->setFocusPolicy(Qt::NoFocus);
    m_wrapper->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_wrapper->resize(this->size());
    m_wrapper->show();

    m_valid = true;

    this->setFocusPolicy(Qt::NoFocus);
    m_parent->setFocusPolicy(Qt::StrongFocus);
    m_parent->setFocus();
    m_window->installEventFilter(m_parent);
}


/*
  Note: In Mesa 25.0.7 (libvulkan_intel.so Wayland WSI) + Qt < 6.9
  there is a bug in vkDestroySwapchainKHR() which will cause
  mythfrontend to crash when switching from Vulkan to OpenGL. I have
  tried to work around it without success. After switching from Vulkan
  to OpenGL, restarting mythfrontend (after the crash) will then work
  fine.
*/
MythPainterWindowVulkan::~MythPainterWindowVulkan()
{
    // N.B. m_render is owned by QVulkanWindow - do not delete/decref
    if (m_window && m_parent)
        m_window->removeEventFilter(m_parent);
    delete m_wrapper;
    m_wrapper = nullptr;
    m_window  = nullptr;

    if (m_vulkan)
        m_vulkan->destroy();
    delete m_vulkan;
    m_vulkan = nullptr;
}

bool MythPainterWindowVulkan::IsValid(void) const
{
    return m_valid;
}

MythWindowVulkan* MythPainterWindowVulkan::GetVulkanWindow(void)
{
    return m_window;
}

void MythPainterWindowVulkan::paintEvent(QPaintEvent* /*PaintEvent*/)
{
    // Defer all UI composition to QVulkanWindow's vblank-paced
    // startNextFrame() rather than forcing a synchronous out-of-band
    // swap inside QWidget::paintEvent.
    if (m_window)
        m_window->requestUpdate();
}

void MythPainterWindowVulkan::resizeEvent(QResizeEvent* ResizeEvent)
{
    if (m_wrapper)
        m_wrapper->resize(ResizeEvent->size());
    MythPainterWindow::resizeEvent(ResizeEvent);
}

bool MythPainterWindowVulkan::event(QEvent* Event)
{
    // On Wayland, QWindowContainer (m_wrapper) covers 100% of this
    // widget, which can cause Qt's widget backing store to clip out
    // paintEvent().  Calling requestUpdate() here coalesces with
    // paintEvent() into a single Wayland frame callback.
    if (Event->type() == QEvent::UpdateLater ||
        Event->type() == QEvent::UpdateRequest)
    {
        if (m_window)
            m_window->requestUpdate();
    }
    return MythPainterWindow::event(Event);
}

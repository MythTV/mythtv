#include "libmythbase/mythlogging.h"
#include "platforms/mythscreensaverandroid.h"
#include <QCoreApplication>
#include <QJniObject>
#define QAndroidJniObject QJniObject

// call in java is :
//
// getWindow().addFlags(
//   WindowManager.
//      LayoutParams.FLAG_FULLSCREEN |
//      WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);

#define LOC      QString("ScreenSaverAndroid: ")

MythScreenSaverAndroid::MythScreenSaverAndroid(QObject *Parent)
  : MythScreenSaver(Parent)
{
}

MythScreenSaverAndroid::~MythScreenSaverAndroid()
{
    MythScreenSaverAndroid::Restore();
}

void MythScreenSaverAndroid::Disable()
{
    QJniObject activity = QNativeInterface::QAndroidApplication::context();
    if (!activity.isValid())
    {
        LOG(VB_GENERAL, LOG_ERR, LOC + "Screen Saver Disable: activity is not valid");
        return;
    }
    QAndroidJniObject::callStaticMethod<void>(
        "org/mythtv/Utility",
        "setSuspendSleep",
        "(Landroid/app/Activity;)V",
        activity.object()
    );
    LOG(VB_GENERAL, LOG_INFO, LOC + "Screen Saver Disabled");
}

void MythScreenSaverAndroid::Restore()
{
    QJniObject activity = QNativeInterface::QAndroidApplication::context();
    if (!activity.isValid())
    {
        LOG(VB_GENERAL, LOG_ERR, LOC + "Screen Saver Restore: activity is not valid");
        return;
    }
    QAndroidJniObject::callStaticMethod<void>(
        "org/mythtv/Utility",
        "setAllowSleep",
        "(Landroid/app/Activity;)V",
        activity.object()
    );
    LOG(VB_GENERAL, LOG_INFO, LOC + "Screen Saver Restored");
}

void MythScreenSaverAndroid::Reset()
{
    // Wake up the screen saver now.
    LOG(VB_GENERAL, LOG_INFO, LOC + "reset");
}

bool MythScreenSaverAndroid::Asleep()
{
    return false;
}

#include "moc_mythscreensaverandroid.cpp"

#pragma once

#include <QCoreApplication>
#include <QMetaObject>
#include <QThread>
#include <functional>

// 在 UI 线程同步执行 fn（可从任意线程调用）。若当前已在 UI 线程则直接执行。
inline void runOnUiSync(const std::function<void()> &fn)
{
    if (QThread::currentThread() == qApp->thread()) {
        fn();
    } else {
        QMetaObject::invokeMethod(qApp, fn, Qt::BlockingQueuedConnection);
    }
}

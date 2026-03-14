#pragma once
#ifndef QPC_GLOBAL_H
#define QPC_GLOBAL_H

#include <QtCore/qglobal.h>


#include <QObject>
#include <atomic>
#include <thread>
#include <functional>
#include <windows.h>
#include <cmath>
#include <mutex>
#include <condition_variable>

#include <QDebug>


#if defined(QPC_LIBRARY)
#define QPC_EXPORT Q_DECL_EXPORT
#else
#define QPC_EXPORT Q_DECL_IMPORT
#endif

#endif // QPC_GLOBAL_H

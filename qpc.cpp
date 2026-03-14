// #include <intrin.h>
#include "qpc.h"

QPC::QPC(QObject* parent): QObject(parent)
{
    QueryPerformanceFrequency(&m_frequency);
    m_frequencyUs = static_cast<double>(m_frequency.QuadPart) / 1000000.0;

    qDebug() << "Timer frequency:" << m_frequency.QuadPart << "Hz,"
             << "Us per count:" << 1.0 / m_frequencyUs;
}

QPC::~QPC() {
    stop();
}

bool QPC::start(int microseconds) {
    if (m_running || microseconds <= 0) {
        return false;
    }

    m_intervalUs = microseconds;
    m_running = true;

    // 重置统计
    m_avgInterval = 0;
    m_maxJitter = -1e9;
    m_minJitter = 1e9;
    m_sampleCount = 0;

    m_worker = std::thread([this]() {

        workerThread();
    });
    qDebug() << "MicrosecondTimer started with" << microseconds << "us";
    return true;
}

void QPC::setupThreadProperties() {
#ifdef Q_OS_WIN
    try {
        HANDLE threadHandle = GetCurrentThread();  // 获取当前线程的伪句柄

        // 2. 设置优先级
        if (!SetThreadPriority(threadHandle, THREAD_PRIORITY_TIME_CRITICAL)) {
            // 降级尝试
            SetThreadPriority(threadHandle, THREAD_PRIORITY_HIGHEST);
        }
        SYSTEM_INFO sysInfo;
        GetSystemInfo(&sysInfo);

        if (sysInfo.dwNumberOfProcessors > 1) {
            DWORD_PTR affinityMask = 1 << 1;  // CPU核心1

            // 直接设置，不需要复制句柄
            DWORD_PTR previousMask = SetThreadAffinityMask(threadHandle, affinityMask);
            if (previousMask == 0) {
                qWarning() << "Failed to set thread affinity. Error:" << GetLastError();
            }
        }
    } catch (...) {
        qWarning() << "Exception occurred while setting thread properties";
    }
#elif defined(Q_OS_LINUX)
    // Linux 平台设置保持不变
    pthread_t threadId = pthread_self();
    struct sched_param param;
    param.sched_priority = 99;

    if (pthread_setschedparam(threadId, SCHED_FIFO, &param) != 0) {
        qWarning() << "Failed to set real-time priority. Need root privileges?";
    }

    cpu_set_t cpuset;
    CPU_ZERO(&cpuset);
    CPU_SET(1, &cpuset);

    if (pthread_setaffinity_np(threadId, sizeof(cpu_set_t), &cpuset) != 0) {
        qWarning() << "Failed to set thread affinity";
    }
#endif
}

void QPC::stop() {
    if (!m_running) return;

    m_running = false;

    {
        std::unique_lock<std::mutex> lock(m_exitMutex);
        m_exitCV.wait(lock, [this]() { return m_exitAcknowledged.load(); });
    }

    if (m_worker.joinable()) {
        m_worker.join();
    }
}

void QPC::setInterval(int microseconds) {
    m_intervalUs = microseconds;
}

void QPC::workerThread() {
    setupThreadProperties();

    LARGE_INTEGER lastTime, currentTime;
    long long targetIntervalCount = static_cast<long long>(m_intervalUs * m_frequencyUs);

    QueryPerformanceCounter(&lastTime);

    while (m_running) {
        // 执行任务
        emit timeout();

        // 精确等待
        LARGE_INTEGER waitStart;
        QueryPerformanceCounter(&waitStart);

        long long elapsedCount;
        do {
            QueryPerformanceCounter(&currentTime);
            elapsedCount = currentTime.QuadPart - waitStart.QuadPart;

            // 计算剩余时间
            long long remainingCount = targetIntervalCount - elapsedCount;

            if (remainingCount > 0) {
                // 转换为微秒判断等待策略
                double remainingUs = remainingCount / m_frequencyUs;

                if (remainingUs > 1000) {  // > 1ms
                    Sleep(static_cast<DWORD>(remainingUs / 1000 * 0.8));
                }
                else if (remainingUs > 100) {  // 100us - 1ms
                    // 短时间等待
                    for (int i = 0; i < 10; i++) {
                        _mm_pause();
                    }
                }
                // < 100us 继续忙等待
            }
        } while (elapsedCount < targetIntervalCount&& m_running);

        // 更新统计
        double actualUs = (currentTime.QuadPart - lastTime.QuadPart) / m_frequencyUs;
        updateStatistics(actualUs);

        lastTime = currentTime;
    }
    {
        m_exitAcknowledged = true;
        m_exitCV.notify_one();
    }
}

void QPC::updateStatistics(double actualInterval) {
    // 计算抖动（实际间隔与目标间隔的差值）
    double jitter = actualInterval - m_intervalUs;

    // 更新最大/最小抖动
    if (jitter > m_maxJitter) m_maxJitter = jitter;
    if (jitter < m_minJitter) m_minJitter = jitter;

    // 更新平均间隔（移动平均）
    m_sampleCount++;
    m_avgInterval = m_avgInterval * (m_sampleCount - 1) / m_sampleCount
                    + actualInterval / m_sampleCount;

    // 每100次采样输出一次统计信息
    if (m_sampleCount % 100 == 0) {
        emit statisticsUpdated(m_avgInterval, m_maxJitter);
    }
}

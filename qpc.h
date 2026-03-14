#ifndef QPC_H
#define QPC_H

#include "QPC_global.h"

class QPC_EXPORT QPC :public QObject
{
    Q_OBJECT
public:
    explicit QPC(QObject* parent = nullptr);
    ~QPC();

    bool start(int microseconds);
    void stop();
    static void destroy(QPC* obj) {
        obj->stop();
        delete obj;  // 在 DLL 内部 delete，保证堆匹配
    }
    // 统计信息
    double getAverageInterval() const { return m_avgInterval; }
    double getMaxJitter() const { return m_maxJitter; }
    double getMinJitter() const { return m_minJitter; }

signals:
    void timeout();
    void statisticsUpdated(double avgInterval, double maxJitter);

public slots:
    void setInterval(int microseconds);

private:
    void workerThread();
    void setupThreadProperties();
    void updateStatistics(double actualInterval);

    std::mutex m_exitMutex;
    std::condition_variable m_exitCV;
    std::atomic<bool> m_exitAcknowledged{false};


    std::atomic<bool> m_running{false};
    std::atomic<long long> m_intervalUs{1000};
    std::thread m_worker;

    LARGE_INTEGER m_frequency;
    double m_frequencyUs;  // 每微秒的计数

    // 统计信息
    std::atomic<double> m_avgInterval{0};
    std::atomic<double> m_maxJitter{0};
    std::atomic<double> m_minJitter{0};
    long long m_sampleCount{0};
};

#endif // QPC_H

#pragma once

#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QVector>

class QWebEngineDownloadRequest;
class QWebEnginePage;

class HibernationManager : public QObject {
    Q_OBJECT

public:
    static constexpr int kFreezeDelayMs = 30 * 60 * 1000;
    static constexpr int kDiscardDelayMs = 4 * 60 * 60 * 1000;
    static constexpr int kLowMemoryMinInactiveMs = 15 * 60 * 1000;
    static constexpr double kLowMemoryThreshold = 0.08;
    static constexpr quint64 kLowMemoryMinAvailBytes = 1024ULL * 1024ULL * 1024ULL;
    static constexpr int kMemoryPollIntervalMs = 30 * 1000;

    static HibernationManager *instance();

    static bool isSystemEnergySaverActive();
    static double availableMemoryRatio();
    static quint64 availableMemoryBytes();
    static bool isLowMemoryCondition(double threshold = kLowMemoryThreshold);

    void registerDownload(QWebEngineDownloadRequest *download);
    bool hasOngoingDownloadForPage(const QWebEnginePage *page) const;

signals:
    void lowMemoryDetected();

private:
    explicit HibernationManager(QObject *parent = nullptr);
    void pruneFinishedDownloads() const;

    struct TrackedDownload {
        QPointer<QWebEngineDownloadRequest> req;
        QPointer<QWebEnginePage> page;
    };

    mutable QVector<TrackedDownload> m_activeDownloads;
    QTimer m_memoryPollTimer;
};

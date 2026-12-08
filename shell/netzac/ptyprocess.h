#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QStringList>

class PtyProcess : public QObject {
    Q_OBJECT

public:
    explicit PtyProcess(QObject *parent = nullptr) : QObject(parent) {}
    ~PtyProcess() override = default;

    static PtyProcess *create(QObject *parent = nullptr);

    virtual bool start(
        const QString &program,
        const QStringList &args,
        int cols,
        int rows) = 0;
    virtual void write(const QByteArray &data) = 0;
    virtual void resize(int cols, int rows) = 0;
    virtual void terminate() = 0;
    virtual bool isRunning() const = 0;

signals:
    void dataReceived(const QByteArray &data);
    void finished(int exitCode);
};

#pragma once

#include <QObject>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

#include <memory>

class HtmlToPdfController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged FINAL)
    Q_PROPERTY(bool backgroundsAvailable READ backgroundsAvailable CONSTANT FINAL)

public:
    enum Paper { A4, Letter, A3, WebPageAuto };
    Q_ENUM(Paper)

    explicit HtmlToPdfController(QObject *parent = nullptr);
    ~HtmlToPdfController() override;

    bool busy() const;
    bool backgroundsAvailable() const;
    Q_INVOKABLE bool validWebsite(const QString &address) const;
    Q_INVOKABLE void convert(const QUrl &source, const QUrl &folder, const QUrl &target,
                             int paper, bool landscape, int marginMm, bool backgrounds,
                             bool allowOnline = false, bool allowScripts = false);
    Q_INVOKABLE void convertWebsite(const QString &address, const QUrl &target,
                                    int paper, bool landscape, int marginMm, bool backgrounds,
                                    bool allowScripts);
    Q_INVOKABLE void cancel();

signals:
    void busyChanged();
    void failed(const QString &message);
    void completed(const QUrl &target);

private:
    struct Job;
    void start(std::shared_ptr<Job> job, const QUrl &target, int paper,
               bool landscape, int marginMm, bool backgrounds);
    void rendered(bool success);
    void finish(const QString &error);

    QTimer m_timeout;
    std::shared_ptr<Job> m_job;
    std::unique_ptr<QObject> m_renderer;
    QThreadPool m_pool;
};

#pragma once

#include <QSaveFile>

// Keep PDF publication atomic with Windows readers and macOS file-only grants.
class PDFAtomicSaveFile final : public QSaveFile
{
public:
    explicit PDFAtomicSaveFile(const QString &filePath);
    ~PDFAtomicSaveFile() override;
    bool open(QIODevice::OpenMode mode) override;
    bool commit();

private:
#ifdef Q_OS_WIN
    QString m_targetPath;
    QString m_stagingPath;
#elif defined(Q_OS_MACOS)
    QString m_targetPath;
    QString m_replacementDirectory;
#endif
};

#include "PDFAtomicSaveFile.h"

#include <QDir>
#include <QFileInfo>
#include <QUrl>

#import <Foundation/Foundation.h>

#include <cerrno>
#include <cstdio>
#include <system_error>

PDFAtomicSaveFile::PDFAtomicSaveFile(const QString &filePath)
    : QSaveFile(filePath)
{
}

PDFAtomicSaveFile::~PDFAtomicSaveFile()
{
    if (!m_replacementDirectory.isEmpty()) {
        if (isOpen()) {
            cancelWriting();
            QSaveFile::commit(); // Discard Qt's temporary file before removing its directory.
        }
        QFile::remove(fileName());
        QDir().rmdir(m_replacementDirectory);
    }
}

bool PDFAtomicSaveFile::open(QIODevice::OpenMode mode)
{
    if (QSaveFile::open(mode))
        return true;

    if (isOpen() || mode != QIODevice::WriteOnly || !m_replacementDirectory.isEmpty())
        return false;
    const QFileInfo target(fileName());
    if (target.exists() && (!target.isFile() || !target.isWritable()))
        return false;
    m_targetPath = target.isSymLink() ? target.canonicalFilePath() : target.absoluteFilePath();
    if (m_targetPath.isEmpty() || !target.absoluteDir().exists())
        return false;

    // The sandbox may allow writes to the selected PDF but deny a sibling
    // temporary file. Ask Foundation for private staging on the same volume.
    @autoreleasepool {
        NSURL *url = [NSFileManager.defaultManager URLForDirectory:NSItemReplacementDirectory
                                                         inDomain:NSUserDomainMask
                                                appropriateForURL:QUrl::fromLocalFile(m_targetPath).toNSURL()
                                                           create:YES error:nullptr];
        if (!url)
            return false;
        m_replacementDirectory = QUrl::fromNSURL(url).toLocalFile();
    }
    setFileName(QDir(m_replacementDirectory).filePath(QStringLiteral("document.pdf")));
    if (!QSaveFile::open(mode))
        return false;
    return !target.exists() || setPermissions(target.permissions());
}

bool PDFAtomicSaveFile::commit()
{
    if (!QSaveFile::commit())
        return false;
    if (m_replacementDirectory.isEmpty())
        return true;

    // Unlike QFile::rename, rename(2) atomically replaces existing files and
    // never falls back to copying over a live document.
    if (::rename(QFile::encodeName(fileName()).constData(),
                 QFile::encodeName(m_targetPath).constData()) != 0) {
        setErrorString(QString::fromStdString(std::system_category().message(errno)));
        return false;
    }
    QDir().rmdir(m_replacementDirectory);
    m_replacementDirectory.clear();
    setFileName(m_targetPath);
    return true;
}

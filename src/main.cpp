#include "ApplicationFonts.h"
#include "ApplicationLanguage.h"
#include "PDFFileOpenHandler.h"
#include "platform/PlatformService.h"

#include <QColorSpace>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QIcon>
#include <QImage>
#include <QPixmap>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
#if defined(TREPDF_WINDOWS_SOFTWARE_RENDERING) || defined(TREPDF_MACOS_SOFTWARE_RENDERING)
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
#endif
    auto *fileOpenHandler = new PDFFileOpenHandler(&app);
    app.installEventFilter(fileOpenHandler);
    auto *platformService = new PlatformService(fileOpenHandler, &app);
    platformService->enqueueArguments(QCoreApplication::arguments().mid(1));

    QCoreApplication::setApplicationName(QStringLiteral("TrePDF"));
#if defined(Q_OS_MACOS) || defined(Q_OS_WIN)
    // Keep the application name stable for existing settings and user data.
    QGuiApplication::setApplicationDisplayName(QStringLiteral("Tre PDF"));
#endif
    QCoreApplication::setApplicationVersion(QStringLiteral(TREPDF_VERSION));
    QCoreApplication::setOrganizationName(QStringLiteral("TreOffice"));
    // Direct launches from CLion can show a generic Dock tile even with a valid bundle icon.
    const auto iconPath = QStringLiteral(":/trepdf/branding/TrePDF-icon-512.png");
#if defined(Q_OS_MACOS) && QT_VERSION_MAJOR == 6 && QT_VERSION_MINOR == 11
    // Qt 6.11's Cocoa bridge can crash converting the tagged sRGB icon to CGImage.
    QImage icon(iconPath);
    icon.setColorSpace({});
    QGuiApplication::setWindowIcon(QIcon(QPixmap::fromImage(icon)));
#else
    QGuiApplication::setWindowIcon(QIcon(iconPath));
#endif

    ApplicationFonts::registerBundledFonts();
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    QQmlApplicationEngine engine;
    ApplicationLanguage::initialize(engine);
    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() { QCoreApplication::exit(-1); },
        Qt::QueuedConnection);

    engine.loadFromModule(QStringLiteral("TrePDF"), QStringLiteral("Main"));

    return app.exec();
}

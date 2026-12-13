#include "librarywindow.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QIcon>

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    app.setApplicationName("mobi2dev");
    app.setStyle("Fusion");
    // The Cocoa plugin sets the running Dock tile, including direct launches
    // of Contents/MacOS/mobi2dev that may start with a cached generic icon.
    const QIcon appIcon(":/app-icon.png");
    if (appIcon.pixmap(128, 128).isNull())
        qWarning("Could not load the embedded Mobi2Dev icon");
    else
        app.setWindowIcon(appIcon);
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addOption({"firmware", "Folder containing a MobiGo 2 firmware set.", "directory"});
    parser.addOption({"emulator", "Path to the mobi2dev emulator companion.", "executable"});
    parser.addPositionalArgument("index", "Open a saved MBASORT.LST file.", "[index]");
    parser.process(app);
    const QDir bundle(QCoreApplication::applicationDirPath());
#if defined(Q_OS_MACOS)
    const auto embedded = bundle.absoluteFilePath("../Helpers/mobigo2_emu");
    const auto defaultEmulator = QFileInfo(embedded).isExecutable() ? embedded :
        bundle.absoluteFilePath("../../../mobi2dev Console.app/Contents/MacOS/mobigo2_emu");
#elif defined(Q_OS_WIN)
    const auto defaultEmulator = bundle.absoluteFilePath("mobigo2_emu.exe");
#else
    const auto defaultEmulator = bundle.absoluteFilePath("emulator/mobigo2_emu");
#endif
    LibraryWindow window(parser.isSet("emulator") ? QFileInfo(parser.value("emulator")).absoluteFilePath() :
                         defaultEmulator, parser.value("firmware"));
    window.show();
    if (!parser.positionalArguments().isEmpty()) window.openIndex(parser.positionalArguments().first());
    return app.exec();
}

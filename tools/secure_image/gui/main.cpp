#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>

#include "mainwindow.h"

/** Parse --sdk-root and create the main window.
 * @param argc Command-line argument count.
 * @param argv Command-line arguments.
 * @return Qt event-loop exit code.
 */
int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("secure_image_gui"));
    QApplication::setOrganizationName(QStringLiteral("g32s10x"));

    QCommandLineParser parser;
    parser.setApplicationDescription(
        QStringLiteral("安全镜像参数配置工具：导入或编辑 autodev .cfg 分区、维护保护项与密钥"
                       "文件路径、生成密钥文件。确认后可写回 .cfg；不产出镜像，也不烧写芯片。"));
    parser.addHelpOption();
    QCommandLineOption sdkRootOption(
        QStringList{QStringLiteral("s"), QStringLiteral("sdk-root")},
        QStringLiteral("SDK 根目录，需同时含 imde.json 与 tools/secure_image/secure_image.py；"
                       "缺省时从当前目录向上探测。"),
        QStringLiteral("path"));
    parser.addOption(sdkRootOption);
    parser.process(app);

    MainWindow window(parser.value(sdkRootOption));
    window.show();
    return app.exec();
}

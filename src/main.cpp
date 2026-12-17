#include "ui/MainWindow.h"

#include <QApplication>

#ifdef MYSSH_ENABLE_MCP
#include <sonde/guitools.h>
#include <sonde/server.h>
#include <sonde/widgetsintegration.h>
#endif

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("MySsh"));
    app.setApplicationVersion(QStringLiteral("0.1"));
    app.setOrganizationName(QStringLiteral("MySsh"));

#ifdef MYSSH_ENABLE_MCP
    // Sonde 调试服务器：只有设置了 SONDE_HTTP 或 SONDE_LOCAL 才会真正监听
    Sonde::Server mcp;
    Sonde::installWidgetsIntegration();
    Sonde::installStandardTools(mcp);
    mcp.listenFromEnvironment();
#endif

    MainWindow window;
    window.show();
    return app.exec();
}

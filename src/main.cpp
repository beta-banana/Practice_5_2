#include "mainwindow.h"
#include <QApplication>
#include <QCommandLineParser>
int main(int argc, char **argv) {
    QApplication app(argc,argv);
    app.setApplicationName("Practical_05_FilteredFleetStation");
    QCommandLineParser args;args.addHelpOption();
    args.addOption({"port","UDP port","port","14540"});
    args.addOption({"simulator","Run standalone UAV simulator (sysid 1..254)","sysid"});
    args.addOption({"demo","Start station with two simulators"});args.process(app);
    bool ok=false;const auto port=args.value("port").toUInt(&ok);
    if(!ok || port==0 || port>65535)return 2;
    if(args.isSet("simulator")) {
        const auto id=args.value("simulator").toUInt(&ok);if(!ok || id==0 || id>254)return 2;
        app.setQuitOnLastWindowClosed(false);
        UavSimulator simulator{quint8(id)};if(!simulator.start(quint16(port)))return 1;
        return app.exec();
    }
    MainWindow window{quint16(port)};window.show();
    if(args.isSet("demo"))window.startDemo();
    return app.exec();
}

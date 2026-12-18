#include "dashboard.h"

#include <csignal>

static volatile std::sig_atomic_t interrupted = 0;
static void interrupt(int) { interrupted=1; }

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    Dashboard window;
    std::signal(SIGINT,interrupt);
    QTimer checkInterrupt;
    QObject::connect(&checkInterrupt,&QTimer::timeout,&window,[&] {
        if (interrupted) { interrupted=0; window.close(); }
    });
    checkInterrupt.start(50);
    window.show();
    return app.exec();
}

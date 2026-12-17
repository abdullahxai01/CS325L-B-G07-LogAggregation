#include "dashboard.h"

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    Dashboard window;
    window.show();
    return app.exec();
}

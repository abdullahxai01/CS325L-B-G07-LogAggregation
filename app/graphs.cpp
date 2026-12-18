#include "dashboard.h"
#include <QFile>
#include <QPainter>
#ifdef B7_QTSVG
#include <QSvgRenderer>
#else
// Ubuntu's desktop SVG runtime can render directly into Qt's ARGB buffer.
// Only needed when the optional QtSvg development package is absent.
extern "C" {
void* rsvg_handle_new_from_file(const char*, void*);
int rsvg_handle_render_cairo(void*, void*);
void g_object_unref(void*);
void* cairo_image_surface_create_for_data(unsigned char*, int, int, int, int);
void* cairo_create(void*);
void cairo_destroy(void*);
void cairo_surface_destroy(void*);
}
#endif

static QImage graph(const QString& file)
{
    QImage image(960,560,QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
#ifdef B7_QTSVG
    QSvgRenderer svg(file);
    if (!svg.isValid()) return {};
    QPainter painter(&image);
    svg.render(&painter);
#else
    auto svg = rsvg_handle_new_from_file(QFile::encodeName(file), nullptr);
    if (!svg) return {};
    auto surface = cairo_image_surface_create_for_data(image.bits(),0,960,560,image.bytesPerLine());
    auto painter = cairo_create(surface);
    bool ok = rsvg_handle_render_cairo(svg,painter);
    cairo_destroy(painter);
    cairo_surface_destroy(surface);
    g_object_unref(svg);
    if (!ok) return {};
#endif
    return image;
}

void Dashboard::graphsRefresh()
{
    for (int i=0; i<4; ++i) {
        auto id = i==3 ? QString("pause") : names[i].toLower();
        QFile csv("experiments/" + id + "_results.csv");
        auto image = graph("experiments/graphs/" + id + ".svg");
        if (!csv.open(QFile::ReadOnly) || image.isNull()) {
            graphs[i]->setText("Graph unavailable · Run make graphs");
            continue;
        }
        graphs[i]->setToolTip(QString::fromUtf8(csv.read(4096)));
        graphs[i]->setPixmap(QPixmap::fromImage(image));
    }
}

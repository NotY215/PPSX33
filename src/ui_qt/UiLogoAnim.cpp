#include "UiLogoAnim.h"
#include <QPainter>
#include <QTimer>
#include <QPixmap>
#include <QtMath>
#include <QPaintEvent>

UiLogoAnim::UiLogoAnim(QWidget* parent) : QWidget(parent) {
    setTileSize(96);
    m_timer = new QTimer(this);
    m_timer->setInterval(33); /* ~30 FPS — smoother and cheaper than 16ms */
    connect(m_timer, &QTimer::timeout, this, &UiLogoAnim::tick);
    setAttribute(Qt::WA_OpaquePaintEvent, false);
    setAttribute(Qt::WA_TranslucentBackground, true);
}

void UiLogoAnim::setTileSize(int side) {
    m_tile = side < 64 ? 64 : (side > 160 ? 160 : side);
    setFixedSize(m_tile, m_tile);
    updateGeometry();
    update();
}

void UiLogoAnim::setLogoPath(const QString& path) { m_path = path; update(); }
void UiLogoAnim::start() { if (m_timer && !m_timer->isActive()) m_timer->start(); }
void UiLogoAnim::stop() { if (m_timer) m_timer->stop(); }

void UiLogoAnim::tick() {
    m_angle += 2.2;
    if (m_angle >= 360.0) m_angle -= 360.0;
    m_pulse += 0.045;
    update();
}

void UiLogoAnim::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const qreal margin = m_tile * 0.08;
    const QRectF r = rect().adjusted(margin, margin, -margin, -margin);
    const QPointF c = r.center();

    /* Outer soft disc */
    {
        QColor fill(13, 21, 36, 220);
        p.setPen(Qt::NoPen);
        p.setBrush(fill);
        p.drawEllipse(r.adjusted(-2, -2, 2, 2));
    }

    /* Rotating dashed ring */
    {
        QPen ring(QColor(0, 229, 255, 180));
        ring.setWidthF(qMax(1.8, m_tile * 0.02));
        ring.setStyle(Qt::DashLine);
        ring.setDashPattern({5, 3});
        p.save();
        p.translate(c);
        p.rotate(m_angle);
        p.translate(-c);
        p.setPen(ring);
        p.setBrush(Qt::NoBrush);
        p.drawEllipse(r);
        p.restore();
    }

    /* Accent arc opposite direction */
    {
        QPen arc(QColor(59, 130, 246, 140));
        arc.setWidthF(qMax(2.0, m_tile * 0.025));
        arc.setCapStyle(Qt::RoundCap);
        p.setPen(arc);
        p.drawArc(r, int((-m_angle * 1.4) * 16), 100 * 16);
    }

    /* Logo — ~58% of tile so it does not crowd the ring */
    QPixmap pm(m_path);
    if (pm.isNull())
        pm = QPixmap(QStringLiteral(":/assets/ppsx33-logo.png"));
    if (!pm.isNull()) {
        const qreal s = 1.0 + 0.025 * qSin(m_pulse);
        const int side = int(m_tile * 0.58 * s);
        QPixmap scaled = pm.scaled(side, side, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        const QPoint tl(int(c.x() - scaled.width() / 2.0),
                        int(c.y() - scaled.height() / 2.0));
        p.drawPixmap(tl, scaled);
    }
}

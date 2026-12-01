#pragma once
#include <QWidget>
#include <QString>
class QTimer;

class UiLogoAnim : public QWidget {
    Q_OBJECT
public:
    explicit UiLogoAnim(QWidget* parent = nullptr);
    void setLogoPath(const QString& path);
    void start();
    void stop();
    /* Preferred display size for the sidebar logo tile (includes ring). */
    void setTileSize(int side);

protected:
    void paintEvent(QPaintEvent* event) override;

private slots:
    void tick();

private:
    QTimer* m_timer = nullptr;
    QString m_path;
    qreal m_angle = 0.0;
    qreal m_pulse = 0.0;
    int m_tile = 96; /* outer widget size */
};

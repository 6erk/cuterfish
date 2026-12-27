// Cutefish Study — native Qt 6 replica of the Casio fx-991DE CW (functional, ROM-free).
#pragma once

#include <QWidget>
#include <memory>

class CasioCalculator : public QWidget
{
    Q_OBJECT
public:
    explicit CasioCalculator(QWidget *parent = nullptr);
    ~CasioCalculator() override;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

    void resetToHome();

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    bool focusNextPrevChild(bool next) override;

private:
    struct Impl;
    std::unique_ptr<Impl> d;
};

#pragma once

#include <QDialog>
#include <QPointF>
#include <QVector>
#include <QWidget>

class QLabel;
class QPushButton;

class SignaturePad : public QWidget
{
    Q_OBJECT
public:
    explicit SignaturePad(QWidget *parent = nullptr);
    void clear();
    bool isEmpty() const;
    QVector<QVector<QPointF>> strokes() const { return m_strokes; }
    QSize sizeHint() const override { return QSize(480, 220); }

signals:
    void changed();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    QVector<QVector<QPointF>> m_strokes;
    bool m_drawing = false;
};

class SignatureDialog : public QDialog
{
    Q_OBJECT
public:
    explicit SignatureDialog(QWidget *parent = nullptr);

    QVector<QVector<QPointF>> normalizedStrokes() const { return m_normalized; }
    bool isEmpty() const { return m_normalized.isEmpty(); }

public slots:
    void accept() override;

private:
    void updateState();
    SignaturePad *m_pad = nullptr;
    QLabel *m_hint = nullptr;
    QPushButton *m_use = nullptr;
    QVector<QVector<QPointF>> m_normalized;
};

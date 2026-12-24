#ifndef TOOLPALETTE_H
#define TOOLPALETTE_H

#include "spring.h"

#include <QButtonGroup>
#include <QElapsedTimer>
#include <QTimer>
#include <QWidget>

class ToolPalette : public QWidget {
    Q_OBJECT

public:
    enum class Tool { Cursor, Hand, Zoom, Measure };
    Q_ENUM(Tool)

    explicit ToolPalette(QWidget *parent = nullptr);

    Tool tool() const;
    void setTool(Tool tool);

signals:
    void toolChanged(ToolPalette::Tool tool);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    void advanceSelection();

    QButtonGroup buttons;
    Spring<double> selectionY{0.0, 32.0};
    QElapsedTimer clock;
    QTimer animationTimer;
};

#endif // TOOLPALETTE_H

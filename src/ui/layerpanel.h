#pragma once

#include "scenegeometry.h"

#include <QDockWidget>
#include <QImage>
#include <QThreadPool>
#include <atomic>
#include <map>

class QLabel;
class QTreeWidget;
class QTreeWidgetItem;
class QPlainTextEdit;
class QSlider;
class QPushButton;
class Viewport;

class LayerPanel : public QDockWidget {
    Q_OBJECT
public:
    explicit LayerPanel(Viewport *view, QWidget *parent);
    ~LayerPanel() override;
    void refresh(int row = 0);
    std::vector<GerbLens::Layer> stackForAppend() const;

signals:
    void addRequested();
    void layersChanged();

private:
    void select(int row);
    void moveLayer(int delta);
    void soloLayer(bool enabled);
    void updateRows();
    void updatePreviews();
    void restoreVisibility(std::vector<GerbLens::Layer> &layers) const;
    Viewport *view;
    QTreeWidget *list;
    int rowOf(QTreeWidgetItem *item) const;
    int currentRow() const;
    void focusCurrent();
    void locate(int row, unsigned code);
    void populate(QTreeWidgetItem *item);
    QPlainTextEdit *inspector;
    QSlider *opacity;
    QPushButton *color;
    QPushButton *up;
    QPushButton *down;
    QPushButton *remove;
    QPushButton *solo;
    QLabel *summary;
    QLabel *details;
    QLabel *hint;
    QLabel *percentage;
    std::vector<bool> visibility;
    using Leaf = std::shared_ptr<const GerbLens::SceneGeometry>;
    std::map<Leaf, QImage> previews;
    std::shared_ptr<std::atomic_bool> cancelled;
    QThreadPool previewPool;
};

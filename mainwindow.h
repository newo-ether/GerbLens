#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <memory>
struct LoadResult;
class QPushButton;

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

class LayerPanel;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

protected:
    bool eventFilter(QObject *object, QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    void createMenus();
    void openGerber(bool append = false);
    void startLoad(QStringList paths, bool append);
    void setLoading(bool active);
    QThread *loader = nullptr;
    std::shared_ptr<LoadResult> pending;
    QPushButton *cancelLoad = nullptr;
    QList<QAction *> fileActions;
    void updateLayerTitle();
    LayerPanel *layers = nullptr;
    void showControls();
    void drawStatus();

    Ui::MainWindow *ui;
    QString exportName = QStringLiteral("GerbLens.png");
    bool firstShow = true;
};
#endif // MAINWINDOW_H

#ifndef WINDOWCONTROLS_H
#define WINDOWCONTROLS_H

#include <QDialog>

class WorkbenchDialog : public QDialog {
public:
    explicit WorkbenchDialog(QWidget *parent);

#ifdef Q_OS_WIN
protected:
    bool nativeEvent(const QByteArray &type, void *message, qintptr *result) override;
    void showEvent(QShowEvent *event) override;
#endif
};

class QMenuBar;
class QWidget;
namespace QWK {
class WidgetWindowAgent;
}

void setupWindowControls(QMenuBar *bar, QWK::WidgetWindowAgent *agent);

QWidget *createDialogTitleBar(QDialog *dialog);

#endif // WINDOWCONTROLS_H

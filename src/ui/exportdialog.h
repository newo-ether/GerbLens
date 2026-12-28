#ifndef EXPORTDIALOG_H
#define EXPORTDIALOG_H

#include "aabb.h"
#include <optional>
#include <QString>

class QWidget;
namespace GerbLens {
struct SceneGeometry;
}

void showExportDialog(QWidget *parent, const GerbLens::SceneGeometry &scene,
                      GerbLens::AABB view, const QString &name,
                      std::optional<GerbLens::AABB> selection = {}, bool cpuDefault = false);

#endif // EXPORTDIALOG_H

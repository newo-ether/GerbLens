#include "layerpanel.h"
#include "cpurenderer.h"
#include "renderparams.h"
#include "viewport.h"

#include <QColorDialog>
#include <QLabel>
#include "gerberdocument.h"
#include <QTreeWidget>
#include <QScrollArea>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSlider>
#include <QSplitter>
#include <QStyledItemDelegate>
#include <QVBoxLayout>
#include <algorithm>

namespace {
enum { Tint = Qt::UserRole, Percent, Preview, Code, Group, Count, Spec, ShapeMark, Dimensions, Columns };
enum Node { File = QTreeWidgetItem::UserType, Table, ApertureRow, Groups, GroupRow };

class LayerAction final : public QPushButton {
public:
    enum Kind { Raise, Lower, Remove };

    LayerAction(Kind kind, const QString &name): QPushButton(name), kind(kind) {
        setFixedSize(26, 26);
        setToolTip(name);
        setAccessibleName(name);
        setObjectName(kind == Remove ? "removeLayer" : "moveLayer");
    }

protected:
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool hover = isEnabled() && (underMouse() || hasFocus());
        if (hover) {
            p.setPen(Qt::NoPen);
            p.setBrush(kind == Remove ? QColor(79, 46, 49) : QColor(54, 60, 70));
            p.drawRoundedRect(rect(), 5, 5);
        }
        p.translate(width() * .5, height() * .5 + (isDown() ? 1 : 0));
        const QColor ink = !isEnabled() ? QColor(94, 101, 112) : hover && kind == Remove
            ? QColor(255, 144, 143) : QColor(192, 201, 215);
        p.setPen(QPen(ink, 1.35, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p.setBrush(Qt::NoBrush);
        if (kind == Remove) {
            p.drawLine(-6, -4, 6, -4);
            p.drawLine(-2, -6, 2, -6);
            p.drawPolyline(QPolygonF{{-4.5, -2}, {-4, 6}, {4, 6}, {4.5, -2}});
            p.drawLine(QLineF(-1.5, -1, -1.5, 3));
            p.drawLine(QLineF(1.5, -1, 1.5, 3));
        }
        else {
            if (kind == Lower) {
                p.rotate(180);
            }
            p.drawLine(0, -5, 0, 6);
            p.drawPolyline(QPolygonF{{-5, 0}, {0, -5}, {5, 0}});
        }
    }

private:
    Kind kind;
};

class LayerTree final : public QTreeWidget {
protected:
    void drawBranches(QPainter *p, const QRect &r, const QModelIndex &idx) const override {
        p->fillRect(r, QColor(32, 34, 38));
        if (idx.parent().isValid()) {
            const int guide = indentation() / 2;
            p->fillRect(guide, r.top(), 1, r.height(), QColor(55, 60, 68));
        }
        if (!model()->hasChildren(idx)) {
            return;
        }
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->translate(r.right() - indentation() / 2, r.center().y());
        if (isExpanded(idx)) {
            p->rotate(90);
        }
        p->setPen(QPen(QColor(166, 179, 197), 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->drawPolyline(QPolygonF{{-2, -4}, {2, 0}, {-2, 4}});
        p->restore();
    }
};

class LayerRow final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &index) const override {
        return {156, !index.parent().isValid() ? 40 : index.parent().parent().isValid() ? 25 : 30};
    }

    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &index) const override {
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->fillRect(opt.rect, QColor(32, 34, 38));
        const bool child = index.parent().isValid();
        const int inset = child ? 1 : 2;
        const QRect r = opt.rect.adjusted(0, inset, -2, -inset);
        const bool checked = index.data(Qt::CheckStateRole).toInt() == Qt::Checked;
        const bool selected = opt.state & QStyle::State_Selected;
        const QColor tint = index.data(Tint).value<QColor>();
        p->setPen(Qt::NoPen);
        p->setBrush(selected ? QColor(41, 68, 100) : (opt.state & QStyle::State_MouseOver)
            ? QColor(51, 55, 63) : QColor(42, 45, 51));
        if (!child || selected || (opt.state & QStyle::State_MouseOver)) {
            p->drawRoundedRect(r, 6, 6);
        }
        QFont font = opt.font;
        font.setPixelSize(child ? 12 : 13);
        p->setFont(font);
        if (child && !index.data(Group).isValid()) {
            const bool code = index.data(Code).isValid();
            const bool header = index.data(Columns).toBool() && (opt.state & QStyle::State_Open);
            const auto *tree = static_cast<const QTreeWidget *>(opt.widget);
            const int start = r.left() + 7 + (header ? tree->indentation() : 0);
            const int end = r.right() - 7;
            const bool compact = end - start < 180;
            if (compact && (header || code)) {
                font.setPixelSize(11);
                p->setFont(font);
            }
            const QFontMetrics fm(font);
            const auto label = header ? tr("Code") : index.data().toString();
            const auto right = header ? tr("Uses") : index.data(Count).toString();
            const QColor muted(153, 167, 186);
            const QColor bright(236, 242, 251);
            p->setPen(selected ? bright : muted);
            p->drawText(r.adjusted(0, 0, -7, 0), Qt::AlignRight | Qt::AlignVCenter, right);
            p->setPen(code ? (selected ? QColor(255, 212, 126) : QColor(224, 231, 241))
                           : (header && !selected ? muted : bright));
            p->drawText(QRect(start, r.y(), end - start, r.height()), Qt::AlignLeft | Qt::AlignVCenter, label);
            if (code || header) {
                const int mark = start + std::max(compact ? 35 : 43, fm.horizontalAdvance(label) + 7);
                const int x = mark + (header ? 0 : compact ? 15 : 18);
                const int width = std::max(0, end - fm.horizontalAdvance(right) - x - 7);
                if (code && width > 0) {
                    p->setPen(QPen(selected ? bright : QColor(156, 173, 195), 1.2));
                    p->setBrush(Qt::NoBrush);
                    const QRectF icon(mark, r.center().y() - 4.5, 9, 9);
                    const auto shape = index.data(ShapeMark).toString();
                    if (shape == "C") {
                        p->drawEllipse(icon);
                    }
                    else if (shape == "R") {
                        p->drawRect(icon);
                    }
                    else if (shape == "O") {
                        p->drawRoundedRect(icon.adjusted(-1, 1.5, 1, -1.5), 3, 3);
                    }
                    else {
                        p->drawText(icon, Qt::AlignCenter, QStringLiteral("*"));
                    }
                }
                const auto text = header ? (compact ? tr("Size (mm)") : tr("Aperture (mm)"))
                                         : index.data(Dimensions).toString();
                p->setPen(selected ? bright : header ? muted : QColor(192, 205, 224));
                p->drawText(QRect(x, r.y(), width, r.height()), Qt::AlignVCenter | Qt::AlignLeft,
                            fm.elidedText(text, Qt::ElideRight, width));
            }
            p->restore();
            return;
        }
        const QPointF center(r.left() + 17, r.center().y());
        p->setPen(QPen(checked ? QColor(222, 231, 243) : QColor(140, 148, 160), 1.4,
                       Qt::SolidLine, Qt::RoundCap));
        p->setBrush(Qt::NoBrush);
        QPainterPath eye;
        eye.moveTo(center + QPointF(-8, 0));
        eye.quadTo(center + QPointF(0, -10), center + QPointF(8, 0));
        eye.quadTo(center + QPointF(0, 10), center + QPointF(-8, 0));
        p->drawPath(eye);
        if (checked) {
            p->drawEllipse(center, 2, 2);
        }
        else {
            p->drawLine(center + QPointF(-7, -7), center + QPointF(7, 7));
            p->setOpacity(.52);
        }
        if (child) {
            p->drawText(r.adjusted(34, 0, -5, 0), Qt::AlignLeft | Qt::AlignVCenter,
                        p->fontMetrics().elidedText(index.data().toString(), Qt::ElideRight, r.width() - 39));
            p->restore();
            return;
        }
        const QRect preview(r.x() + 33, r.y() + 5, 37, 26);
        p->setBrush(QColor(17, 19, 23));
        p->setPen(Qt::NoPen);
        p->drawRoundedRect(preview, 5, 5);
        const QImage image = index.data(Preview).value<QImage>();
        if (!image.isNull()) {
            p->setRenderHint(QPainter::SmoothPixmapTransform);
            p->drawImage(preview, image);
        }
        const int x = preview.right() + 9;
        const QRect name(x, r.y(), r.right() - x - 55, r.height());
        p->setPen(QColor(237, 241, 248));
        p->drawText(name, Qt::AlignVCenter | Qt::AlignLeft,
                    p->fontMetrics().elidedText(index.data().toString(), Qt::ElideMiddle, name.width()));
        p->setPen(Qt::NoPen);
        p->setBrush(tint);
        p->drawRoundedRect(QRect(r.right() - 49, r.center().y() - 4, 8, 8), 2, 2);
        font.setPixelSize(12);
        p->setFont(font);
        p->setPen(QColor(186, 196, 210));
        p->drawText(r.adjusted(0, 0, -6, 0), Qt::AlignVCenter | Qt::AlignRight,
                    QString::number(index.data(Percent).toInt()) + "%");
        p->restore();
    }

    bool editorEvent(QEvent *event, QAbstractItemModel *model, const QStyleOptionViewItem &opt,
                     const QModelIndex &index) override {
        if (!index.data(Qt::CheckStateRole).isValid()) {
            return false;
        }
        if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonRelease ||
            event->type() == QEvent::MouseButtonDblClick) {
            auto *mouse = static_cast<QMouseEvent *>(event);
            if (mouse->button() != Qt::LeftButton || mouse->position().x() < opt.rect.x() ||
                mouse->position().x() - opt.rect.x() >= 33) {
                return false;
            }
            if (event->type() == QEvent::MouseButtonRelease) {
                const bool visible = index.data(Qt::CheckStateRole).toInt() == Qt::Checked;
                model->setData(index, visible ? Qt::Unchecked : Qt::Checked, Qt::CheckStateRole);
            }
            return true;
        }
        return QStyledItemDelegate::editorEvent(event, model, opt, index);
    }
};

QImage thumbnail(const GerbLens::SceneGeometry &g, const std::atomic_bool *stop) {
    const auto box = g.bounds();
    if (!box) {
        return {};
    }
    const auto center = (box->min + box->max) * .5;
    const auto extent = box->max - box->min;
    const double scale = std::min(98.0 / std::max(1e-9, extent.x), 66.0 / std::max(1e-9, extent.y));
    GerbLens::RenderParams params{{center.x, center.y}, scale, {108, 76}};
    params.mask = true;
    GerbLens::CpuRenderer renderer;
    renderer.submit(g);
    if (!renderer.renderTile(g, params, stop)) {
        return {};
    }
    return renderer.image();
}

QImage tinted(const QImage &mask, const QColor &color) {
    QImage result(mask.size(), QImage::Format_ARGB32_Premultiplied);
    if (!result.isNull()) {
        result.fill(color);
        result.setAlphaChannel(mask);
    }
    return result;
}
} // namespace

LayerPanel::LayerPanel(Viewport *viewport, QWidget *parent):
    QDockWidget(tr("Layers"), parent),
    view(viewport),
    list(new LayerTree),
    inspector(new QPlainTextEdit),
    opacity(new QSlider(Qt::Horizontal)),
    color(new QPushButton),
    up(new LayerAction(LayerAction::Raise, tr("Up"))),
    down(new LayerAction(LayerAction::Lower, tr("Down"))),
    remove(new LayerAction(LayerAction::Remove, tr("Remove"))),
    solo(new QPushButton(tr("Solo"))),
    summary(new QLabel),
    details(new QLabel),
    hint(new QLabel),
    percentage(new QLabel) {
    setObjectName("layerSidebar");
    setFeatures(QDockWidget::DockWidgetClosable);
    setAllowedAreas(Qt::RightDockWidgetArea);
    auto *title = new QWidget;
    title->setFixedHeight(0);
    setTitleBarWidget(title);
    setMinimumWidth(258);
    setMaximumWidth(520);
    previewPool.setMaxThreadCount(1);
    auto *body = new QWidget;
    body->setObjectName("layerBody");
    body->setStyleSheet(
        "QWidget#layerBody {background:#202226;border-radius:12px}"
        "QLabel {color:#eceef3;font-size:13px;font-weight:600}"
        "QLabel#heading {font-size:15px} QLabel#muted {color:#a5b0c0;font-size:12px;font-weight:400}"
        "QLabel#hint {color:#939faf;font-size:11px;font-weight:400}"
        "QWidget#divider {background:#343940}"
        "QTreeWidget {background:transparent;border:none;outline:none;selection-background-color:transparent}"
        "QScrollBar:vertical {background:transparent;width:8px;margin:0}"
        "QScrollBar::handle:vertical {background:#454b54;min-height:24px;border-radius:4px}"
        "QScrollBar::add-line:vertical,QScrollBar::sub-line:vertical {height:0}"
        "QScrollBar::add-page:vertical,QScrollBar::sub-page:vertical {background:transparent}"
        "QPlainTextEdit {background:#191b1f;color:#d5d9e1;border:none;border-radius:7px;padding:6px;font-size:12px}"
        "QPushButton {color:#cbd4e1;background:transparent;border:none;border-radius:5px;padding:4px 7px;font-size:12px}"
        "QPushButton:hover {background:#363c46;color:#f6f9ff} QPushButton:disabled {color:#777f8d}"
        "QPushButton#addLayer,QPushButton:checked {background:#294464;color:#badaff}"
        "QPushButton#addLayer:hover {background:#32557d} QPushButton#collapseLayers {font-size:18px;padding:0}"
        "QSplitter::handle {background:qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0.42 #202226,"
        "stop:0.45 #393e47,stop:0.55 #393e47,stop:0.58 #202226)}"
        "QSplitter::handle:hover {background:#519cff}"
        "QSlider::groove:horizontal {height:4px;background:#41454e;border-radius:2px}"
        "QSlider::sub-page:horizontal {background:#197ff5}"
        "QSlider::handle:horizontal {width:12px;background:#f4f6fa;margin:-4px 0;border-radius:6px}");
    auto *layout = new QVBoxLayout(body);
    layout->setContentsMargins(12, 11, 12, 11);
    layout->setSpacing(6);
    const auto divider = [] {
        auto *line = new QWidget;
        line->setObjectName("divider");
        line->setFixedHeight(1);
        return line;
    };
    auto *header = new QHBoxLayout;
    auto *add = new QPushButton(tr("+ Add"));
    add->setObjectName("addLayer");
    auto *collapse = new QPushButton(QStringLiteral("\u203a"));
    collapse->setObjectName("collapseLayers");
    collapse->setFixedSize(26, 26);
    collapse->setToolTip(tr("Hide Layers (L)"));
    auto *heading = new QLabel(windowTitle());
    heading->setObjectName("heading");
    header->setSpacing(6);
    header->addWidget(heading);
    summary->setObjectName("muted");
    summary->setToolTip(tr("Visible layers / total layers"));
    header->addWidget(summary);
    header->addStretch();
    add->setFixedSize(58, 26);
    header->addWidget(add);
    header->addWidget(collapse);
    layout->addLayout(header);
    auto *tools = new QHBoxLayout;
    tools->setSpacing(2);
    solo->setObjectName("soloLayer");
    solo->setCheckable(true);
    solo->setToolTip(tr("Show only the selected layer. Click again to restore visibility."));
    tools->addWidget(solo);
    auto *all = new QPushButton(tr("Show all"));
    all->setObjectName("showAllLayers");
    tools->addWidget(all);
    tools->addStretch();
    tools->addWidget(up);
    tools->addWidget(down);
    tools->addSpacing(6);
    tools->addWidget(remove);
    layout->addLayout(tools);
    layout->addWidget(divider());
    auto *split = new QSplitter(Qt::Vertical);
    split->setChildrenCollapsible(false);
    split->setHandleWidth(9);
    auto *stack = new QWidget;
    auto *controls = new QVBoxLayout(stack);
    controls->setContentsMargins(0, 0, 0, 3);
    controls->setSpacing(7);
    list->setItemDelegate(new LayerRow(list));
    list->setMouseTracking(true);
    list->setHeaderHidden(true);
    list->setIndentation(15);
    list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    list->setObjectName("layerTree");
    list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    list->setMinimumHeight(40);
    controls->addWidget(list, 1);
    controls->addWidget(divider());
    auto *status = new QHBoxLayout;
    details->setObjectName("muted");
    details->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    hint->setObjectName("hint");
    status->addWidget(details, 1);
    status->addWidget(hint);
    controls->addLayout(status);
    auto *style = new QHBoxLayout;
    style->setSpacing(9);
    color->setToolTip(tr("Layer color"));
    color->setAccessibleName(tr("Layer color"));
    color->setFixedSize(20, 20);
    style->addWidget(color);
    auto *label = new QLabel(tr("Opacity"));
    label->setObjectName("muted");
    style->addWidget(label);
    opacity->setRange(0, 100);
    opacity->setToolTip(tr("Display opacity"));
    style->addWidget(opacity, 1);
    percentage->setObjectName("muted");
    percentage->setFixedWidth(34);
    percentage->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    style->addWidget(percentage);
    controls->addLayout(style);
    split->addWidget(stack);
    auto *info = new QWidget;
    auto *objects = new QVBoxLayout(info);
    objects->setContentsMargins(0, 4, 0, 0);
    objects->addWidget(new QLabel(tr("Object stack")));
    inspector->setReadOnly(true);
    inspector->setMinimumHeight(40);
    objects->addWidget(inspector);
    split->addWidget(info);
    split->setSizes({380, 168});
    info->hide();
    connect(inspector, &QPlainTextEdit::textChanged, this, [this, info] {
        info->setVisible(!inspector->document()->isEmpty());
        if (!info->isHidden() && list->currentItem()) {
            list->scrollToItem(list->currentItem());
        }
    });
    layout->addWidget(split);
    auto *scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setStyleSheet("QScrollArea {background:#202226;border:none}");
    scroll->setWidget(body);
    setWidget(scroll);
    connect(view, &Viewport::featureLocated, this, &LayerPanel::locate);
    connect(collapse, &QPushButton::clicked, this, &QWidget::hide);
    connect(add, &QPushButton::clicked, this, &LayerPanel::addRequested);
    connect(view, &Viewport::inspected, this, [this](const QString &text) {
        inspector->setPlainText(text);
        if (!text.isEmpty()) {
            show();
        }
    });
    connect(solo, &QPushButton::clicked, this, &LayerPanel::soloLayer);
    connect(all, &QPushButton::clicked, this, [this] {
        auto layers = view->scene().layers;
        for (auto &layer : layers) {
            layer.visible = true;
            layer.groups.clear();
        }
        visibility.clear();
        solo->setChecked(false);
        view->setLayers(std::move(layers), false);
        updateRows();
    });
    connect(list, &QTreeWidget::itemExpanded, this, &LayerPanel::populate);
    connect(list, &QTreeWidget::itemCollapsed, this, [this](QTreeWidgetItem *node) {
        for (auto *item = list->currentItem(); item && item->parent(); item = item->parent()) {
            if (item->parent() == node) {
                list->setCurrentItem(node);
                break;
            }
        }
    });
    connect(list, &QTreeWidget::currentItemChanged, this, [this](auto *item, auto *old) {
        const int row = rowOf(item);
        if (row < 0) {
            return;
        }
        inspector->clear();
        if (solo->isChecked() && row != rowOf(old)) {
            soloLayer(true);
        }
        focusCurrent();
        select(row);
    });
    connect(list, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *item) {
        auto layers = view->scene().layers;
        const int row = rowOf(item);
        if (row < 0 || row >= int(layers.size())) {
            return;
        }
        auto &layer = layers.rbegin()[row];
        const bool checked = item->checkState(0) == Qt::Checked;
        if (item->type() == GroupRow) {
            if (layer.groups.empty()) {
                layer.groups.assign(layer.document->layerNames.size(), 1);
            }
            layer.groups[item->data(0, Group).toUInt()] = checked;
            if (std::ranges::find(layer.groups, 0u) == layer.groups.end()) {
                layer.groups.clear();
            }
        }
        else if (item->type() == File) {
            visibility.clear();
            solo->setChecked(false);
            layer.visible = checked;
        }
        else {
            return;
        }
        view->setLayers(std::move(layers), false);
        updateRows();
    });
    connect(opacity, &QSlider::valueChanged, this, [this](int value) {
        const int row = currentRow();
        if (row >= 0) {
            auto layers = view->scene().layers;
            layers.rbegin()[row].opacity = value;
            view->setLayers(std::move(layers), false);
            updateRows();
        }
    });
    connect(color, &QPushButton::clicked, this, [this] {
        const int row = currentRow();
        if (row < 0) {
            return;
        }
        auto layers = view->scene().layers;
        auto &layer = layers.rbegin()[row];
        const auto chosen = QColorDialog::getColor(layer.color, this, tr("Layer color"));
        if (chosen.isValid()) {
            layer.color = chosen;
            view->setLayers(std::move(layers), false);
            updateRows();
        }
    });
    connect(up, &QPushButton::clicked, this, [this] { moveLayer(-1); });
    connect(down, &QPushButton::clicked, this, [this] { moveLayer(1); });
    connect(remove, &QPushButton::clicked, this, [this] { moveLayer(0); });
    refresh();
}

LayerPanel::~LayerPanel() {
    *cancelled = true;
    previewPool.clear();
    previewPool.waitForDone();
}

int LayerPanel::rowOf(QTreeWidgetItem *item) const {
    if (!item) {
        return -1;
    }
    while (item->parent()) {
        item = item->parent();
    }
    return list->indexOfTopLevelItem(item);
}

int LayerPanel::currentRow() const {
    return rowOf(list->currentItem());
}

void LayerPanel::focusCurrent() {
    const int row = currentRow();
    const auto code = row < 0 ? 0u : list->currentItem()->data(0, Code).toUInt();
    auto layers = view->scene().layers;
    bool changed = false;
    for (int i = 0; i < int(layers.size()); ++i) {
        auto &layer = layers.rbegin()[i];
        const unsigned next = i == row ? code : 0;
        changed |= layer.focusCode != next;
        layer.focusCode = next;
    }
    if (changed) {
        view->setLayers(std::move(layers), false);
    }
}

void LayerPanel::locate(int row, unsigned code) {
    if (row < 0) {
        if (!list->currentItem() || !list->currentItem()->data(0, Code).isValid()) {
            return;
        }
        row = currentRow();
    }
    auto *root = list->topLevelItem(row);
    if (!root) {
        return;
    }
    auto *target = root;
    if (code && root->childCount() && root->child(0)->type() == Table) {
        auto *table = root->child(0);
        root->setExpanded(true);
        table->setExpanded(true);
        for (int i = 0; i < table->childCount(); ++i) {
            auto *item = table->child(i);
            if (item->data(0, Code).toUInt() == code) {
                target = item;
                break;
            }
        }
    }
    list->setCurrentItem(target);
    list->scrollToItem(target);
}

void LayerPanel::populate(QTreeWidgetItem *node) {
    if (node->childCount() || (node->type() != Table && node->type() != Groups)) {
        return;
    }
    const QSignalBlocker block(list);
    const auto &layer = view->scene().layers.rbegin()[rowOf(node)];
    const auto &doc = *layer.document;
    if (node->type() == Groups) {
        for (unsigned i = 0; i < doc.layerNames.size(); ++i) {
            const auto name = QString::fromStdString(doc.layerNames[i]);
            auto *item = new QTreeWidgetItem(node, {name.isEmpty() ? tr("Unnamed") : name}, GroupRow);
            item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
            item->setData(0, Group, i);
            item->setCheckState(0, layer.groups.empty() || layer.groups[i] ? Qt::Checked : Qt::Unchecked);
            item->setToolTip(0, item->text(0).toHtmlEscaped());
        }
        return;
    }
    using namespace GerbLens;
    std::vector<ApertureId> ids;
    ids.reserve(doc.apertures.size());
    for (const auto &entry : doc.apertures) {
        ids.push_back(entry.first);
    }
    std::ranges::sort(ids);
    const auto mm = [](double value) { return QString::number(value, 'g', 7); };
    for (const auto id : ids) {
        const auto it = doc.definitions.find(id);
        const QString definition = it == doc.definitions.end() ? QString{} : QString::fromStdString(it->second);
        struct ApertureLabel { QString mark, dimensions; };
        const auto [mark, dimensions] = std::visit([&]<class T>(const T &a) -> ApertureLabel {
            if constexpr (std::is_same_v<T, CircleAperture>) {
                return {"C", mm(a.diameter)};
            }
            else if constexpr (std::is_same_v<T, PathAperture>) {
                return {{}, definition.section(',', 0, 0)};
            }
            else {
                return {std::is_same_v<T, RectangleAperture> ? "R" : "O",
                        mm(a.width) + QStringLiteral("\u00d7") + mm(a.height)};
            }
        }, doc.apertures.at(id));
        const auto spec = mark.isEmpty() ? dimensions + tr("  Path") : mark + "  " + dimensions + " mm";
        const auto count = doc.usage.contains(id) ? doc.usage.at(id) : 0;
        auto *item = new QTreeWidgetItem(node, {QString("D%1").arg(id)}, ApertureRow);
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        item->setData(0, Code, id);
        item->setData(0, Count, QString::number(count));
        item->setData(0, Spec, spec);
        item->setData(0, ShapeMark, mark);
        item->setData(0, Dimensions, dimensions);
        QString tip = tr("D%1   %2\n%3 operations\n%4").arg(id).arg(spec).arg(count).arg(definition);
        if (const auto attrs = doc.apertureAttributes.find(id); attrs != doc.apertureAttributes.end()) {
            for (const auto &[key, value] : attrs->second) {
                tip += "\n" + QString::fromStdString(key + "  " + value);
            }
        }
        item->setToolTip(0, tip);
    }
}

void LayerPanel::restoreVisibility(std::vector<GerbLens::Layer> &layers) const {
    if (visibility.size() == layers.size()) {
        for (std::size_t i = 0; i < layers.size(); ++i) {
            layers[i].visible = visibility[i];
        }
    }
}

std::vector<GerbLens::Layer> LayerPanel::stackForAppend() const {
    auto layers = view->scene().layers;
    restoreVisibility(layers);
    for (auto &layer : layers) {
        layer.focusCode = 0;
    }
    // Adding the first real file replaces the built-in example.
    std::erase_if(layers, [](const auto &layer) { return !layer.document; });
    return layers;
}

void LayerPanel::soloLayer(bool enabled) {
    auto layers = view->scene().layers;
    const int row = currentRow();
    if (enabled && row >= 0) {
        if (visibility.empty()) {
            for (const auto &layer : layers) {
                visibility.push_back(layer.visible);
            }
        }
        for (auto &layer : layers) {
            layer.visible = &layer == &layers.rbegin()[row];
        }
    }
    else {
        restoreVisibility(layers);
        visibility.clear();
    }
    view->setLayers(std::move(layers), false);
    updateRows();
}

void LayerPanel::moveLayer(int delta) {
    auto layers = view->scene().layers;
    const int row = currentRow();
    if (row < 0 || row + delta < 0 || row + delta >= int(layers.size())) {
        return;
    }
    restoreVisibility(layers);
    if (delta) {
        std::swap(layers.rbegin()[row], layers.rbegin()[row + delta]);
    }
    else {
        layers.erase(layers.end() - 1 - row);
    }
    view->setLayers(std::move(layers), false);
    refresh(row + delta);
    emit layersChanged();
}

void LayerPanel::refresh(int row) {
    const QSignalBlocker block(list);
    visibility.clear();
    solo->setChecked(false);
    list->clear();
    const auto &layers = view->scene().layers;
    for (auto it = layers.rbegin(); it != layers.rend(); ++it) {
        auto *item = new QTreeWidgetItem(list, {it->name}, File);
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
        QString tip = it->name;
        if (const auto &doc = it->document) {
            if (!doc->imageName.empty()) {
                tip += "\n" + QString::fromStdString(doc->imageName);
            }
            const auto branch = [&](int type, const QString &title, std::size_t count) {
                auto *node = new QTreeWidgetItem(item, {title}, type);
                node->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
                node->setData(0, Count, QString::number(count));
                node->setData(0, Columns, type == Table);
                node->setToolTip(0, tr("%1 (%2)").arg(title).arg(count));
                node->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
            };
            if (!doc->apertures.empty()) {
                branch(Table, tr("D code table"), doc->apertures.size());
            }
            if (doc->layerNames.size() > 1) {
                branch(Groups, tr("Layers"), doc->layerNames.size());
            }
            else if (!doc->layerNames.empty()) {
                tip += "\n" + QString::fromStdString(doc->layerNames.front());
            }
        }
        item->setToolTip(0, tip.toHtmlEscaped());
    }
    list->setCurrentItem(list->topLevelItem(std::min(row, list->topLevelItemCount() - 1)));
    focusCurrent();
    updatePreviews();
    updateRows();
}

void LayerPanel::updatePreviews() {
    if (cancelled) {
        *cancelled = true;
        previewPool.clear();
    }
    cancelled = std::make_shared<std::atomic_bool>(false);
    const auto &layers = view->scene().layers;
    std::map<Leaf, QImage> retained;
    for (int row = 0; row < list->topLevelItemCount(); ++row) {
        const auto leaf = layers.rbegin()[row].geometry;
        if (auto it = previews.find(leaf); it != previews.end()) {
            retained.emplace(leaf, it->second);
            continue;
        }
        previewPool.start([this, leaf, row, stop = cancelled] {
            QImage mask;
            try {
                mask = thumbnail(*leaf, stop.get());
            }
            catch (...) {
                return;
            }
            if (!*stop && !mask.isNull()) {
                QMetaObject::invokeMethod(this, [this, leaf, row, stop, mask] {
                    if (*stop) {
                        return;
                    }
                    previews.emplace(leaf, mask);
                    const QSignalBlocker block(list);
                    auto *item = list->topLevelItem(row);
                    item->setData(0, Preview, tinted(mask, item->data(0, Tint).value<QColor>()));
                }, Qt::QueuedConnection);
            }
        });
    }
    previews.swap(retained);
}

void LayerPanel::updateRows() {
    const QSignalBlocker block(list);
    inspector->clear();
    const auto &layers = view->scene().layers;
    int shown = 0;
    for (int row = 0; row < list->topLevelItemCount(); ++row) {
        const auto &layer = layers.rbegin()[row];
        auto *item = list->topLevelItem(row);
        item->setCheckState(0, layer.visible ? Qt::Checked : Qt::Unchecked);
        for (int k = 0; k < item->childCount(); ++k) {
            auto *node = item->child(k);
            if (node->type() == Groups) {
                for (int i = 0; i < node->childCount(); ++i) {
                    node->child(i)->setCheckState(0, layer.groups.empty() || layer.groups[i] ? Qt::Checked : Qt::Unchecked);
                }
            }
        }
        item->setData(0, Percent, layer.opacity);
        if (item->data(0, Tint).value<QColor>() != layer.color) {
            item->setData(0, Tint, layer.color);
            if (auto it = previews.find(layer.geometry); it != previews.end()) {
                item->setData(0, Preview, tinted(it->second, layer.color));
            }
        }
        shown += layer.visible && layer.opacity > 0;
    }
    summary->setText(tr("%1/%2").arg(shown).arg(list->topLevelItemCount()));
    select(currentRow());
}

void LayerPanel::select(int row) {
    up->setEnabled(row > 0);
    down->setEnabled(row >= 0 && row + 1 < list->topLevelItemCount());
    remove->setEnabled(row >= 0);
    opacity->setEnabled(row >= 0);
    color->setEnabled(row >= 0);
    solo->setEnabled(row >= 0 && list->topLevelItemCount() > 1);
    const QSignalBlocker block(opacity);
    const auto *item = list->currentItem();
    const bool focused = row >= 0 && item && item->type() == ApertureRow;
    details->setStyleSheet(focused ? "color:#ffd47e" : "");
    details->setToolTip({});
    hint->setText(focused ? tr("Esc to clear") : tr("V  Inspect"));
    hint->setVisible(row >= 0);
    if (row < 0) {
        color->setStyleSheet("background:#343940");
        percentage->clear();
        details->setText(tr("Add a Gerber file to begin."));
        opacity->setValue(0);
        return;
    }
    const auto &layer = view->scene().layers.rbegin()[row];
    opacity->setValue(layer.opacity);
    percentage->setText(QString::number(layer.opacity) + "%");
    color->setStyleSheet(QString("QPushButton {background:%1;border:1px solid #687381;padding:0}"
                                "QPushButton:hover {border:2px solid #7ebaff}").arg(layer.color.name()));
    if (focused) {
        details->setText(tr("%1   %2 uses").arg(item->text(0), item->data(0, Count).toString()));
        details->setToolTip(item->toolTip(0));
        return;
    }
    const auto box = layer.geometry->bounds();
    if (box) {
        const auto extent = box->max - box->min;
        const auto size = tr("%1 \u00d7 %2 mm").arg(extent.x, 0, 'f', 3).arg(extent.y, 0, 'f', 3);
        details->setText(size);
        details->setToolTip(size);
    }
    else {
        details->clear();
    }
}

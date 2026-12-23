#pragma once

#include <QCheckBox>
#include <QIcon>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QString>
#include <QStyleOptionButton>

namespace appearance {

enum class Icon { Gamepad, Library, Browse, Device, Settings, Search, Folder, Info, Check, Arrow, Refresh, Alert };

inline QPixmap glyph(Icon icon, const QColor &color, int size) {
    QPixmap pixmap(size * 2, size * 2);
    pixmap.setDevicePixelRatio(2);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(size / 24.0, size / 24.0);
    painter.setPen(QPen(color, 1.65, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    const auto line = [&painter](qreal x1, qreal y1, qreal x2, qreal y2) {
        painter.drawLine(QPointF(x1, y1), QPointF(x2, y2));
    };
    const auto path = [&painter](std::initializer_list<QPointF> points) {
        painter.drawPolyline(points.begin(), int(points.size()));
    };
    switch (icon) {
    case Icon::Gamepad: {
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRoundedRect(QRectF(1, 4, 22, 16), 5, 5);
        painter.setBrush(QColor("#102544"));
        painter.drawRoundedRect(QRectF(7, 7, 10, 10), 1.5, 1.5);
        painter.setPen(QPen(QColor("#102544"), 1.15, Qt::SolidLine, Qt::RoundCap));
        line(3, 12, 6, 12);
        line(4.5, 10.5, 4.5, 13.5);
        painter.drawPoint(QPointF(19, 11));
        painter.drawPoint(QPointF(21, 13));
        break;
    }
    case Icon::Library:
        painter.drawRoundedRect(QRectF(2.5, 6, 19, 12), 4, 4);
        line(6, 12, 11, 12);
        line(8.5, 9.5, 8.5, 14.5);
        painter.drawPoint(QPointF(15.5, 11));
        painter.drawPoint(QPointF(18.5, 13));
        break;
    case Icon::Browse:
        line(12, 3, 12, 15);
        path({{7.5, 11}, {12, 15.5}, {16.5, 11}});
        path({{3.5, 15}, {3.5, 20.5}, {20.5, 20.5}, {20.5, 15}});
        break;
    case Icon::Device:
        painter.drawRoundedRect(QRectF(3, 4, 18, 12), 2, 2);
        line(9, 20, 15, 20);
        line(12, 16, 12, 20);
        break;
    case Icon::Settings:
        painter.drawEllipse(QPointF(12, 12), 6, 6);
        painter.drawEllipse(QPointF(12, 12), 2.3, 2.3);
        for (int i = 0; i < 8; ++i) {
            line(12, 6, 12, 3);
            painter.translate(12, 12);
            painter.rotate(45);
            painter.translate(-12, -12);
        }
        break;
    case Icon::Search:
        painter.drawEllipse(QPointF(10.5, 10.5), 5.7, 5.7);
        line(15, 15, 20, 20);
        break;
    case Icon::Folder:
        path({{2.8, 19}, {2.8, 5}, {9.7, 5}, {12.3, 8}, {21, 8}, {21, 19}, {2.8, 19}});
        break;
    case Icon::Info:
        painter.drawEllipse(QPointF(12, 12), 8.5, 8.5);
        painter.drawPoint(QPointF(12, 8.0));
        line(12, 11, 12, 16);
        break;
    case Icon::Check:
        path({{5, 12}, {10, 17}, {19, 7}});
        break;
    case Icon::Arrow:
        line(4, 12, 19, 12);
        path({{14, 7}, {19, 12}, {14, 17}});
        break;
    case Icon::Refresh:
        painter.drawArc(QRectF(4, 4, 16, 16), 65 * 16, 295 * 16);
        path({{14, 4}, {20, 7}, {20, 2}});
        break;
    case Icon::Alert:
        path({{12, 3}, {21, 20}, {3, 20}, {12, 3}});
        line(12, 9, 12, 13);
        painter.drawPoint(QPointF(12, 16.5));
        break;
    }
    return pixmap;
}

// Qt stylesheets replace the native check mark along with the indicator.
// Keep Qt's label, focus, hit testing and accessibility, and draw a scalable tick.
class CheckBox final : public QCheckBox {
public:
    explicit CheckBox(const QString &text, QWidget *parent = nullptr) : QCheckBox(text, parent) {
        setProperty("themed", true);
        setCursor(Qt::PointingHandCursor);
    }

protected:
    void paintEvent(QPaintEvent *event) override {
        QCheckBox::paintEvent(event);
        if (checkState() == Qt::Unchecked) return;
        QStyleOptionButton option;
        initStyleOption(&option);
        const auto box = style()->subElementRect(QStyle::SE_CheckBoxIndicator, &option, this);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.translate(box.topLeft());
        painter.scale(box.width() / 18.0, box.height() / 18.0);
        painter.setPen(QPen(QColor("#161529"), 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        if (checkState() == Qt::PartiallyChecked) {
            painter.drawLine(QPointF(4.5, 9), QPointF(13.5, 9));
        } else {
            const QPointF tick[]{{4.5, 9}, {7.5, 12}, {13.5, 5.8}};
            painter.drawPolyline(tick, 3);
        }
    }
};

inline QPixmap themePreview(bool purple) {
    QPixmap preview(224, 124);
    preview.setDevicePixelRatio(2);
    preview.fill(Qt::transparent);
    QPainter painter(&preview);
    painter.setRenderHint(QPainter::Antialiasing);
    const QColor frame(purple ? "#766087" : "#4d729d");
    const QColor surface(purple ? "#302545" : "#1d3658");
    const QColor rail(purple ? "#1f192f" : "#112640");
    const QColor accent(purple ? "#f38ec8" : "#ffae46");
    painter.setPen(frame);
    painter.setBrush(surface);
    painter.drawRoundedRect(QRectF(1, 1, 110, 60), 7, 7);
    painter.setPen(Qt::NoPen);
    painter.setBrush(rail);
    painter.drawRoundedRect(QRectF(5, 6, 30, 50), 4, 4);
    painter.setBrush(accent);
    painter.drawRoundedRect(QRectF(9, 13, 22, 7), 2, 2);
    painter.setBrush(frame);
    painter.drawRoundedRect(QRectF(9, 26, 17, 4), 2, 2);
    painter.drawRoundedRect(QRectF(9, 35, 17, 4), 2, 2);
    painter.drawRoundedRect(QRectF(42, 12, 38, 6), 2, 2);
    painter.setBrush(frame.darker(125));
    painter.drawRoundedRect(QRectF(42, 25, 62, 9), 3, 3);
    painter.drawRoundedRect(QRectF(42, 39, 62, 9), 3, 3);
    return preview;
}

inline QString stylesheet(bool purple) {
    QString text = QStringLiteral(R"QSS(
    QWidget { color: #f0f5ff; font-size: 13px; }
    QFrame#Shell { background: @background; }
    QFrame#Rail { background: qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 @rail,stop:1 @railEnd);
                  border-right: 1px solid @border; }
    QFrame#Workspace { background: qradialgradient(cx:0.88,cy:0.03,radius:1.04,fx:0.88,fy:0.03,
                                                  stop:0 @glow,stop:1 @background); }
    QFrame#DeviceGroup { border-left: 1px solid @line; }
    QFrame#Divider { background: @border; min-height: 1px; max-height: 1px; }
    QFrame[panel="true"], QDialog {
        background: qlineargradient(x1:0,y1:0,x2:1,y2:1,stop:0 @panelTop,stop:1 @panel);
        border: 1px solid @border; border-radius: 14px;
    }
    QDialog { border: none; border-radius: 0; }
    QFrame#FirmwareRow { background: @rail; border: 1px solid @border; border-radius: 10px; }
    QFrame[row="true"] { background: @panel; border: 1px solid @border; border-radius: 12px; }
    QFrame[row="true"]:hover { background: @panelTop; border-color: @line; }
    QLabel[role="heading"] { font-size: 30px; font-weight: 750; color: #f7faff; }
    QLabel[role="brand"] { font-size: 22px; font-weight: 750; }
    QLabel[role="title"] { font-size: 19px; font-weight: 700; }
    QLabel[role="game"] { font-size: 15px; font-weight: 650; }
    QLabel[role="muted"] { color: @muted; }
    QLabel[role="small"] { color: @muted; font-size: 12px; }
    QLabel[role="caps"] { color: @light; font-size: 12px; font-weight: 700; }
    QLabel[role="value"] { font-size: 22px; font-weight: 700; }
    QLabel[role="pill"] { background: @soft; color: @light; border: 1px solid @line;
                         border-radius: 10px; padding: 6px 10px; }
    QLabel[role="gameArt"] { background: @soft; border: 1px solid @line; border-radius: 10px; }
    QLabel[role="message"] { color: @light; background: @soft; border: 1px solid @line;
                            border-radius: 10px; padding: 9px 12px; }
    QLabel[role="step"] { color: @accent; font-size: 12px; font-weight: 700; }
    QLabel[role="success"] { color: #76e3a8; font-weight: 650; }
    QCheckBox[themed="true"] { spacing: 10px; min-height: 24px; font-weight: 600; }
    QCheckBox[themed="true"]::indicator {
        width: 16px; height: 16px; border: 1px solid @muted; border-radius: 5px; background: @rail;
    }
    QCheckBox[themed="true"]::indicator:hover { border-color: @accent; background: @hover; }
    QCheckBox[themed="true"]::indicator:checked, QCheckBox[themed="true"]::indicator:indeterminate {
        border-color: @accent; background: qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 @accent,stop:1 @accentEnd);
    }
    QCheckBox[themed="true"]::indicator:checked:hover { background: @accent; }
    QCheckBox[themed="true"]::indicator:focus { border-color: @light; }
    QCheckBox[themed="true"]:focus { color: @accent; }
    QCheckBox[themed="true"]:disabled { color: @muted; }
    QCheckBox[themed="true"]::indicator:disabled { border-color: @line; background: @soft; }
    QCheckBox[themed="true"]::indicator:checked:disabled { background: @muted; }
    /* Align wrapped hints with the label after the 18px indicator and 10px gap. */
    QLabel[role="checkHint"] { padding-left: 28px; color: @muted; }
    QPushButton {
        background: @soft; border: 1px solid @line; border-radius: 9px;
        min-height: 19px; padding: 9px 15px; font-size: 13px; font-weight: 600;
    }
    QPushButton:hover { background: @hover; border-color: @muted; }
    QPushButton:pressed { background: @panelTop; }
    QPushButton:focus, QComboBox:focus, QLineEdit:focus { border-color: @accent; }
    QPushButton:disabled { background: @panel; border-color: @border; color: @muted; }
    QPushButton[role="nav"] { background: transparent; border: 1px solid transparent;
                            padding: 11px 12px; text-align: left; }
    QPushButton[role="nav"]:hover { background: @soft; }
    QPushButton[role="nav"]:checked { background: qlineargradient(x1:0,y1:0,x2:1,y2:0,stop:0 @active,stop:1 @activeEnd);
                                      border-color: @activeLine; color: #ffffff; }
    QPushButton[role="primary"] {
        background: qlineargradient(x1:0,y1:0,x2:0,y2:1,stop:0 @accent,stop:1 @accentEnd);
        border-color: @accent; color: @accentText; font-weight: 700;
    }
    QPushButton[role="primary"]:hover { background: @accent; }
    QPushButton[role="primary"]:pressed { background: @accentEnd; }
    QPushButton[role="primary"]:disabled { background: @panel; border-color: @border; color: @muted; }
    QPushButton[role="danger"] { background: #522535; border-color: #b65969; color: #ffdbdf; }
    QPushButton[role="danger"]:hover { background: #893143; border-color: #ff9a9f; color: white; }
    QPushButton[role="danger"]:pressed { background: #702033; }
    QPushButton[role="danger"]:disabled { background: @panel; border-color: @border; color: @muted; }
    QPushButton[role="link"] { background: transparent; border-color: transparent; color: @light; }
    QPushButton[role="link"]:hover { background: @soft; }
    QPushButton[role="link"]:disabled { color: @muted; }
    QPushButton[role="theme"]:checked { border: 2px solid @accent; padding: 8px 14px; }
    QLineEdit, QComboBox {
        background: @panel; border: 1px solid @line; border-radius: 9px;
        min-height: 19px; padding: 9px 12px; selection-background-color: @active;
    }
    QComboBox { padding-right: 22px; }
    QComboBox::drop-down { subcontrol-origin: padding; subcontrol-position: top right; width: 23px; border: none; }
    QComboBox QAbstractItemView { background: @panel; border: 1px solid @line; color: #f0f5ff;
                                selection-background-color: @hover; }
    QFileDialog { background: @background; border: none; }
    QFileDialog QAbstractItemView { background: @panel; alternate-background-color: @panelTop;
                                    border: 1px solid @border; border-radius: 7px;
                                    selection-background-color: @hover; selection-color: #ffffff; }
    QFileDialog QAbstractItemView::item { padding: 3px 4px; }
    QFileDialog QAbstractItemView::item:disabled { color: @muted; }
    QFileDialog QHeaderView::section { background: @soft; color: @light; border: none;
                                     padding: 6px 8px; }
    QFileDialog QToolButton { background: @soft; border: 1px solid @line;
                              border-radius: 6px; padding: 5px; }
    QFileDialog QToolButton:hover { background: @hover; }
    QFileDialog QPushButton:default { background: @accent; border-color: @accent; color: @accentText; }
    QScrollArea, QWidget#RowCanvas { background: transparent; border: none; }
    QScrollBar:vertical { width: 9px; background: transparent; margin: 0 0 0 2px; }
    QScrollBar::handle:vertical { background: @line; min-height: 27px; border-radius: 3px; }
    QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
    QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: transparent; }
    QScrollBar:horizontal { height: 8px; background: transparent; }
    QScrollBar::handle:horizontal { background: @line; min-width: 24px; border-radius: 3px; }
    QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal { width: 0; }
    QScrollBar::add-page:horizontal, QScrollBar::sub-page:horizontal { background: transparent; }
    QProgressBar { background: @rail; border: 1px solid @line; border-radius: 5px; max-height: 11px; }
    QProgressBar::chunk { background: @accent; border-radius: 4px; }
    QProgressBar#StorageBar::chunk { background: @meter; }
    QToolTip { background: @panelTop; color: #f0f5ff; border: 1px solid @line; padding: 5px; }
    )QSS");
    struct Tone { const char *name; const char *blue; const char *violet; };
    static const Tone tones[] = {
        {"@background", "#0e1b30", "#171429"}, {"@glow", "#192f50", "#302445"},
        {"@railEnd", "#122844", "#251b3b"}, {"@rail", "#101f37", "#1a182c"},
        {"@border", "#2a4263", "#49375f"}, {"@line", "#3b5679", "#624c7b"},
        {"@soft", "#1d3556", "#362849"}, {"@hover", "#2b466a", "#493662"},
        {"@panelTop", "#1c3353", "#332645"}, {"@panel", "#172b47", "#282039"},
        {"@muted", "#a4b7d1", "#bfb0d2"}, {"@light", "#cfdef0", "#e7d8f4"},
        {"@activeLine", "#cc8744", "#d66caa"}, {"@activeEnd", "#633c2b", "#633057"},
        {"@active", "#a65620", "#a03e7e"}, {"@accentText", "#291405", "#2b1023"},
        {"@accentEnd", "#ee8b29", "#e85a9f"}, {"@accent", "#ffb552", "#ffa4d2"},
        {"@meter", "#55baf6", "#d191fa"},
    };
    for (const auto &tone : tones) text.replace(tone.name, purple ? tone.violet : tone.blue);
    return text;
}

} // namespace appearance

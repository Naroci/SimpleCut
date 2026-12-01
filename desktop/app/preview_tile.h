#pragma once
#include <QButtonGroup>
#include <QPixmap>
#include <QRadioButton>
#include <QScrollArea>

class QHBoxLayout;
namespace sc {
QPixmap optionImage(const QString &name);
QPixmap angleImage(int degrees);

// Size a tool flyout to its illustrations, scrolling only when the viewport is smaller.
class PreviewPanel : public QScrollArea {
    Q_OBJECT
public:
    explicit PreviewPanel(QWidget *parent);
    void fitToViewport();
};

class PreviewTile final : public QRadioButton {
public:
    PreviewTile(const QString &title,QPixmap image,const QString &help,QSize size,int captionHeight,QWidget *parent=nullptr);
    void useCutLayout() { cutLayout=true; }
    void useInlineLayout() { inlineLayout=true; }
    void setFileBadges(int count,const QString &extension);
protected:
    bool hitButton(const QPoint &point) const override { return rect().contains(point); }
    void paintEvent(QPaintEvent *) override;
private:
    QPixmap image;
    int captionHeight,fileCount=0;
    QString extension;
    bool cutLayout=false,inlineLayout=false;
};

class PreviewChoices final : public QWidget {
    Q_OBJECT
public:
    explicit PreviewChoices(QString accessibleName,QWidget *parent=nullptr);
    PreviewTile *add(int id,QString title,QPixmap image,QString help,QSize size,int captionHeight=22);
    QButtonGroup *group;
private:
    QHBoxLayout *row;
};
}

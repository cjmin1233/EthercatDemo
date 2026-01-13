#ifndef ETHERCATWIDGET_H
#define ETHERCATWIDGET_H

#include <QMap>
#include <QWidget>

namespace Ui {
class EthercatWidget;
}

class Ethercatmanager;
class SlaveWidget;

class EthercatWidget : public QWidget {
    Q_OBJECT

public:
    explicit EthercatWidget(QWidget* parent = nullptr);
    ~EthercatWidget();

signals:
    void outputChanged(int slave, int idx, bool checked);

public slots:
    void onInputChanged(int slave, int byteOffset, uint8_t value);

private:
    void refresh();
    void refreshInput(int slave, int byteOffset, uint8_t value);

private:
    Ui::EthercatWidget* ui;

    Ethercatmanager*        m_Manager      = nullptr;
    QMap<int, SlaveWidget*> m_SlaveWidgets = {};
};

#endif // ETHERCATWIDGET_H

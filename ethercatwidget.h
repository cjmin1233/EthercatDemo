#ifndef ETHERCATWIDGET_H
#define ETHERCATWIDGET_H

#include <QWidget>

namespace Ui {
class EthercatWidget;
}

class EthercatWidget : public QWidget {
    Q_OBJECT

public:
    explicit EthercatWidget(QWidget* parent = nullptr);
    ~EthercatWidget();

signals:
    void outputChanged(int slave, int byteOffset, uint8_t value);

public slots:
    void onInputChanged(int slave, int byteOffset, uint8_t value) { }

private:
    Ui::EthercatWidget* ui;
};

#endif // ETHERCATWIDGET_H

#ifndef SLAVEWIDGET_H
#define SLAVEWIDGET_H

#include <QButtonGroup>
#include <QToolButton>
#include <QWidget>

namespace Ui {
class SlaveWidget;
}

class SlaveWidget : public QWidget {
    Q_OBJECT

public:
    explicit SlaveWidget(int idx, int oBits, int iBits, QWidget* parent = nullptr);
    ~SlaveWidget();

    void refresh();
    void refreshOutput();
    void refreshInput();
    void refreshInput(int byteOffset, uint8_t value);

    int getSlaveIdx() const { return m_SlaveIdx; }

signals:
    void outputChanged(int slave, int idx, bool checked);

private slots:
    void onOutputToggled(int id, bool checked);

private:
    static const QString s_iconPaths[2]; // 0: ledLow, 1: ledHigh

    Ui::SlaveWidget* ui;

    int m_SlaveIdx;
    int m_oBits;
    int m_iBits;

    QButtonGroup* m_outputGroup;
    QButtonGroup* m_inputGroup;
};

#endif // SLAVEWIDGET_H

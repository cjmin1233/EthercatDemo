#include "ethercatwidget.h"
#include "ui_ethercatwidget.h"

#include "ethercatmanager.h"
#include "slavewidget.h"

#include <QLayout>
#include <QVBoxLayout>

EthercatWidget::EthercatWidget(QWidget* parent)
    : QWidget(parent)
    , ui(new Ui::EthercatWidget)
{
    ui->setupUi(this);

    const QString ifname = "\\Device\\NPF_{1ADF9951-9FC1-4966-866A-BD3F84ECB3D6}";
    // const QString ifname = "\\Device\\NPF_{EA40D331-1518-459D-88C8-91614F3343BE}";

    m_Manager = new Ethercatmanager(this);

    if (!m_Manager->connectMaster(ifname)) {
        // connect failed
        return;
    }

    // // refresh slave widgets
    // refresh();

    // // connect data <-> widget
    // const EthercatData& data = m_Manager->getData();
    // connect(&data, &EthercatData::inputChanged,
    //         this, &EthercatWidget::onInputChanged);

    // connect(this, &EthercatWidget::outputChanged,
    //         &data, &EthercatData::onOutputChanged);
}

EthercatWidget::~EthercatWidget()
{
    delete ui;
}

// slot: input changed
void EthercatWidget::onInputChanged(int slave, int byteOffset, uint8_t value)
{
    refreshInput(slave, byteOffset, value);
}

// refresh all slave widgets
void EthercatWidget::refresh()
{
    if (m_Manager == nullptr) {
        return;
    }

    QLayout* baseLayout = ui->scrollAreaWidgetContents->layout();
    if (baseLayout == nullptr) {
        auto* v = new QVBoxLayout(ui->scrollAreaWidgetContents);
        ui->scrollAreaWidgetContents->setLayout(v);
        baseLayout = v;
    }

    baseLayout->setSpacing(2);
    baseLayout->setContentsMargins(5, 5, 5, 5);
    baseLayout->setAlignment(Qt::AlignLeft);

    // clear existing slave widgets
    for (auto it = m_SlaveWidgets.begin(); it != m_SlaveWidgets.end(); ++it) {
        if (baseLayout) {
            baseLayout->removeWidget(it.value());
        }
        it.value()->deleteLater();
    }
    m_SlaveWidgets.clear();

    const int   count    = m_Manager->getSlaveCount();
    const auto& data     = m_Manager->getData().getDatas();
    const int   byteBits = 8;
    // create slave widgets
    for (int i = 1; i <= count; ++i) {
        auto* slaveWidget = new SlaveWidget(i, byteBits * data[i].oBytes, byteBits * data[i].iBytes, this);

        // connect output changed signal
        connect(slaveWidget, &SlaveWidget::outputChanged,
                this, [this](int slave, int idx, bool checked) {
                    emit outputChanged(slave, idx, checked);
                });

        m_SlaveWidgets.insert(i, slaveWidget);

        if (baseLayout) {
            baseLayout->addWidget(slaveWidget);
        }
    }
}

// refreshInput input bit for given slave and byte
void EthercatWidget::refreshInput(int slave, int byteOffset, uint8_t value)
{
    if (m_Manager == nullptr) {
        return;
    }

    const auto& data     = m_Manager->getData().getDatas();
    const int   byteBits = 8;
    // get or create slave widget
    auto* slaveWidget = m_SlaveWidgets.value(slave, nullptr);
    if (slaveWidget == nullptr) {
        slaveWidget = new SlaveWidget(slave, byteBits * data[slave].oBytes, byteBits * data[slave].iBytes, this);

        m_SlaveWidgets.insert(slave, slaveWidget);

        if (QLayout* baseLayout = ui->scrollAreaWidgetContents->layout()) {
            baseLayout->addWidget(slaveWidget);
        }
    }

    slaveWidget->refreshInput(byteOffset, value);
}

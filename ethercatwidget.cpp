#include "ethercatwidget.h"
#include "ui_ethercatwidget.h"

#include "ethercatmanager.h"

EthercatWidget::EthercatWidget(QWidget* parent)
    : QWidget(parent)
    , ui(new Ui::EthercatWidget)
{
    ui->setupUi(this);

    const QString ifname = "\\Device\\NPF_{EA40D331-1518-459D-88C8-91614F3343BE}";

    Ethercatmanager* manager = new Ethercatmanager(this);

    if (!manager->connectMaster(ifname)) {
        // connect failed
        return;
    }

    // connect data <-> widget
    const EthercatData& data = manager->getData();
    connect(&data, &EthercatData::inputChanged,
            this, &EthercatWidget::onInputChanged);

    connect(this, &EthercatWidget::outputChanged,
            &data, &EthercatData::onOutputChanged);
}

EthercatWidget::~EthercatWidget()
{
    delete ui;
}

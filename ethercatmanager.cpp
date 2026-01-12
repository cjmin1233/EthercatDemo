#include "ethercatmanager.h"

#include <QDebug>

Ethercatmanager::Ethercatmanager(QObject* parent)
    : QObject { parent }
    , m_Master()
    , m_Data(this)
    , m_PollTimer(new QTimer(this))
{
    m_PollTimer->setInterval(50);

    connect(m_PollTimer, &QTimer::timeout,
            this, &Ethercatmanager::pollInputs);

    // connect manager <-> data
    connect(this, &Ethercatmanager::inputsUpdated,
            &m_Data, &EthercatData::onInputChanged);

    connect(&m_Data, &EthercatData::outputChanged,
            this, &Ethercatmanager::setOutput);

    // create thread to handle slave error handling in OP
}

Ethercatmanager::~Ethercatmanager()
{
    disconnectMaster();
}

bool Ethercatmanager::connectMaster(const QString& ifname)
{
    if (!m_Master.init(ifname.toStdString())) {
        qWarning() << "EtherCAT init failed";
        return false;
    }

    if (!m_Master.start()) {
        qWarning() << "EtherCAT start failed";
        return false;
    }

    m_SlaveCount = ec_slavecount;
    m_PollTimer->start();

    qDebug() << "EtherCAT connected, slaves: " << m_SlaveCount;
    return true;
}

void Ethercatmanager::disconnectMaster()
{
    if (m_PollTimer->isActive()) {
        m_PollTimer->stop();
    }

    m_Master.stop();
}

void Ethercatmanager::pollInputs()
{
    for (int slave = 1; slave <= m_SlaveCount; ++slave) {
        int iLoop = ec_slave[slave].Ibytes;
        if ((iLoop == 0) && (ec_slave[slave].Ibits > 0)) {
            iLoop = 1;
        }
        if (iLoop > 8) {
            iLoop = 8;
        }

        qDebug() << "Input: ";
        for (int byte = 0; byte < iLoop; ++byte) {
            uint8_t value = m_Master.getInput(slave, byte);
            qDebug() << value << " ";

            emit inputsUpdated(slave, byte, value);
        }
    }
}

void Ethercatmanager::setOutput(int slave, int byteOffset, uint8_t value)
{
    m_Master.setOutput(slave, byteOffset, value);
}

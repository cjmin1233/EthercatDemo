#include "ethercatmanager.h"

#include <QDebug>

Ethercatmanager::Ethercatmanager(QObject* parent)
    : QObject { parent }
    , m_Master()
    , m_Data(this)
    , m_PollTimer(new QTimer(this))
{
    m_PollTimer->setInterval(50);

    // connect timer -> poll inputs
    connect(m_PollTimer, &QTimer::timeout,
            this, &Ethercatmanager::pollInputs);

    // connect manager <-> data
    connect(this, &Ethercatmanager::inputsUpdated,
            &m_Data, &EthercatData::onInputChanged);

    connect(&m_Data, &EthercatData::outputChanged,
            this, &Ethercatmanager::setOutput);
}

Ethercatmanager::~Ethercatmanager()
{
    disconnectMaster();
}

// connect to EtherCAT master on given interface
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
    // set slave bits info
    for (int i = 1; i <= ec_slavecount; ++i) {
        // determine output bytes
        // note: if Obytes==0 and Obits>0, then at least 1 byte is used
        // (e.g. for bit devices)
        // and limit to max 8 bytes
        uint32_t oLoop = ec_slave[i].Obytes;
        if ((oLoop == 0) && (ec_slave[i].Obits > 0)) {
            oLoop = 1;
        }
        if (oLoop > 8) {
            oLoop = 8;
        }
        // determine input bytes
        uint32_t iLoop = ec_slave[i].Ibytes;
        if ((iLoop == 0) && (ec_slave[i].Ibits > 0)) {
            iLoop = 1;
        }
        if (iLoop > 8) {
            iLoop = 8;
        }

        m_Data.m_mapData[i] = { {}, {}, oLoop, iLoop };
    }
    m_PollTimer->start();

    qDebug() << "EtherCAT connected, slaves: " << m_SlaveCount;
    return true;
}

// disconnect from EtherCAT master
void Ethercatmanager::disconnectMaster()
{
    if (m_PollTimer->isActive()) {
        m_PollTimer->stop();
    }

    m_Master.stop();
}

// poll inputs from all slaves
void Ethercatmanager::pollInputs()
{
    for (int i = 1; i <= m_SlaveCount; ++i) {
        int iLoop = m_Data.m_mapData[i].iBytes;

        for (int byte = 0; byte < iLoop; ++byte) {
            uint8_t value = m_Master.getInput(i, byte);

            emit inputsUpdated(i, byte, value);
        }
    }
}

// set output bit for given slave and byte
void Ethercatmanager::setOutput(int slave, int byteOffset, uint8_t value)
{
    m_Master.setOutput(slave, byteOffset, value);
}

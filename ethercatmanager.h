#ifndef ETHERCATMANAGER_H
#define ETHERCATMANAGER_H

#include <QObject>
#include <QTimer>

#include "ethercatdata.h"
#include "ethercatmaster.h"

class Ethercatmanager : public QObject {
    Q_OBJECT
public:
    explicit Ethercatmanager(QObject* parent = nullptr);
    ~Ethercatmanager();

    const EthercatData& getData() const { return m_Data; }
    const int           getSlaveCount() const { return ec_slavecount; }

    bool connectMaster(const QString& ifname);
    void disconnectMaster();

signals:
    void inputsUpdated(int slave, int byteOffset, uint8_t value);
    // void stateChanged(QString state);

public slots:
    void setOutput(int slave, int byteOffset, uint8_t value);

private:
    void pollInputs();

private:
    EthercatMaster m_Master;
    EthercatData   m_Data;
    QTimer*        m_PollTimer { nullptr };

    int m_SlaveCount = 0;
};

#endif // ETHERCATMANAGER_H

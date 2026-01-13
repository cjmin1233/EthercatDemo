#ifndef ETHERCATDATA_H
#define ETHERCATDATA_H

#include <QMap>
#include <QObject>

struct DigitalIO {
    uint8_t output[8] {};
    uint8_t input[8] {};

    uint32_t oBytes = 0;
    uint32_t iBytes = 0;
};

class Ethercatmanager;

class EthercatData : public QObject {
    Q_OBJECT
public:
    explicit EthercatData(QObject* parent = nullptr);

    uint8_t getOutput(int slave, int byteOffset) const { return m_mapData.value(slave).output[byteOffset]; }
    uint8_t getInput(int slave, int byteOffset) const { return m_mapData.value(slave).input[byteOffset]; }

    const QMap<int, DigitalIO>& getDatas() const { return m_mapData; }

signals:
    void outputChanged(int slave, int byteOffset, uint8_t value);
    void inputChanged(int slave, int byteOffset, uint8_t value);

public slots:
    void onOutputChanged(int slave, int idx, bool checked);
    void onInputChanged(int slave, int byteOffset, uint8_t value);

private:
    QMap<int, DigitalIO> m_mapData;

    friend class Ethercatmanager;
};

#endif // ETHERCATDATA_H

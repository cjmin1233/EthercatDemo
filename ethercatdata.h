#ifndef ETHERCATDATA_H
#define ETHERCATDATA_H

#include <QMap>
#include <QObject>

struct DigitalIO {
    uint8_t output[8] {};
    uint8_t input[8] {};
};

class EthercatData : public QObject {
    Q_OBJECT
public:
    explicit EthercatData(QObject* parent = nullptr);

    bool getOutput(int slave, int byteOffset) const { return m_Data.value(slave).output[byteOffset]; }
    bool getInput(int slave, int byteOffset) const { return m_Data.value(slave).input[byteOffset]; }

signals:
    void outputChanged(int slave, int byteOffset, uint8_t value);
    void inputChanged(int slave, int byteOffset, uint8_t value);

public slots:
    void onOutputChanged(int slave, int byteOffset, uint8_t value);
    void onInputChanged(int slave, int byteOffset, uint8_t value);

private:
    QMap<int, DigitalIO> m_Data;
};

#endif // ETHERCATDATA_H

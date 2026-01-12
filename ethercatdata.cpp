#include "ethercatdata.h"

EthercatData::EthercatData(QObject* parent)
    : QObject { parent }
{
}

void EthercatData::onOutputChanged(int slave, int byteOffset, uint8_t value)
{
    auto& io = m_Data[slave];

    if (io.output[byteOffset] != value) {
        io.output[byteOffset] = value;

        emit outputChanged(slave, byteOffset, value);
    }
}

void EthercatData::onInputChanged(int slave, int byteOffset, uint8_t value)
{
    auto& io = m_Data[slave];

    if (io.input[byteOffset] != value) {
        io.input[byteOffset] = value;

        emit inputChanged(slave, byteOffset, value);
    }
}

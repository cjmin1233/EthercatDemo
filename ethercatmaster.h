#ifndef ETHERCATMASTER_H
#define ETHERCATMASTER_H

#include <atomic>
#include <chrono>
#include <string>
#include <thread>

extern "C" {
#include "ethercat.h"
}

class EthercatMaster {
public:
    EthercatMaster() = default;
    ~EthercatMaster()
    {
        if (m_Running) { stop(); }
    }

    bool init(const std::string& ifname);
    bool start();
    void stop();

    // PDO access
    uint8_t getInput(int slave, int byteOffset) const;
    void    setOutput(int slave, int byteOffset, uint8_t value);

    int    getExpectedWKC() const { return m_ExpectedWKC; }
    int    getCurrentWKC() const { return m_CurrentWKC.load(); }
    uint16 getSlaveState(int slave) const
    {
        if (slave > 0 && slave <= ec_slavecount) {
            return ec_slave[slave].state;
        }
        return 0;
    }

private:
    void processLoop();
    bool requestOperationalState();
    void ecatCheck();
    void slavesCheck();

private:
    std::atomic<bool> m_Running { false };

    std::thread m_Worker;
    std::thread m_ErrorHandler;

    char m_IOmap[4096] = {};

    int              m_ExpectedWKC = 0;
    std::atomic<int> m_CurrentWKC { 0 };
    int              m_CurrentGroup = 0;
};

#endif // ETHERCATMASTER_H

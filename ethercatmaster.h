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

private:
    void processLoop();
    bool requestOperationalState();
    void ecatCheck();
    void slavesCheck();

private:
    std::atomic<bool> m_Running { false };
    std::atomic<bool> m_TransitionInProgress { false };

    std::thread m_Worker;
    std::thread m_ErrorHandler;

    std::chrono::steady_clock::time_point m_LastTransition = {};

    char m_IOmap[4096] = {};

    int m_ExpectedWKC  = 0;
    int m_CurrentWKC   = 0;
    int m_CurrentGroup = 0;
};

#endif // ETHERCATMASTER_H

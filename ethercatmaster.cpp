#include "ethercatmaster.h"

#include <iostream>

#define CONTROLWORD_OFFSET 0
#define VELOCITY_OFFSET    6

// initialize EtherCAT master
bool EthercatMaster::init(const std::string& ifname)
{
    if (!ec_init(ifname.c_str())) {
        std::cout << "ec_init failed on" << ifname << std::endl;
        return false;
    }

    std::cout << "ec_init on " << ifname << " succeeded" << std::endl;

    if (ec_config_init(FALSE) <= 0) {
        std::cout << "No slaves found" << std::endl;
        ec_close();
        return false;
    }

    std::cout << ec_slavecount << " slaves found" << std::endl;

    // map IO
    // pIOmap points to IO memory
    ec_config_map(&m_IOmap);
    // configure distributed clocks
    ec_configdc();

    std::cout << "Slaves mapped, state to SAFE_OP" << std::endl;

    // wait for all slaves to reach SAFE_OP state
    ec_statecheck(0, EC_STATE_SAFE_OP, EC_TIMEOUTSTATE * 4);

    // calculate expected WKC
    m_ExpectedWKC = (ec_group[m_CurrentGroup].outputsWKC * 2) + ec_group[m_CurrentGroup].inputsWKC;
    std::cout << "Expected WKC : " << m_ExpectedWKC << std::endl;

    return requestOperationalState();
}

// start process data exchange
bool EthercatMaster::start()
{
    if (m_Running) { return false; }

    m_Running = true;

    int slaveId = 1;
    ec_readstate();
    std::cout << "[start] current state is : " << ec_slave[slaveId].state << std::endl;
    // ec_slave[slaveId].state = EC_STATE_PRE_OP;
    // ec_writestate(slaveId);
    // ec_statecheck(slaveId, EC_STATE_PRE_OP, EC_TIMEOUTSTATE);

    int32_t vel = 1'000'000;
    int     wkc = ec_SDOwrite(slaveId, 0x60FF, 0, FALSE,
                              sizeof(vel), &vel, EC_TIMEOUTRXM);
    if (wkc <= 0) {
        std::cerr << "Target Velocity write failed!" << std::endl;
        return false;
    }
    std::cout << "Target Velocity set to " << vel << " in Pre-Op" << std::endl;

    // ec_slave[slaveId].state = EC_STATE_OPERATIONAL;
    // ec_writestate(slaveId);
    // ec_statecheck(slaveId, EC_STATE_OPERATIONAL, EC_TIMEOUTSTATE);

    int8_t mode = 3;
    ec_SDOwrite(slaveId, 0x6060, 0, FALSE, sizeof(mode), &mode, EC_TIMEOUTRXM);

    uint16_t* ctrlPtr = (uint16_t*)(ec_slave[slaveId].outputs + CONTROLWORD_OFFSET);

    *ctrlPtr = 0x0006;
    ec_send_processdata();
    ec_receive_processdata(EC_TIMEOUTRET);

    *ctrlPtr = 0x0007;
    ec_send_processdata();
    ec_receive_processdata(EC_TIMEOUTRET);

    *ctrlPtr = 0x000F;
    ec_send_processdata();
    ec_receive_processdata(EC_TIMEOUTRET);

    ec_send_processdata();
    ec_receive_processdata(EC_TIMEOUTRET);

    m_Worker       = std::thread(&EthercatMaster::processLoop, this);
    m_ErrorHandler = std::thread(&EthercatMaster::ecatCheck, this);

    return true;
}

// stop process data exchange
void EthercatMaster::stop()
{
    m_Running = false;

    // wait for threads to finish
    if (m_Worker.joinable()) m_Worker.join();
    if (m_ErrorHandler.joinable()) m_ErrorHandler.join();

    int slaveId = 1;

    uint16_t* ctrlPtr = (uint16_t*)(ec_slave[slaveId].outputs + CONTROLWORD_OFFSET);
    *ctrlPtr          = 0x0006;
    ec_send_processdata();
    ec_receive_processdata(EC_TIMEOUTRET);

    ec_slave[0].state = EC_STATE_INIT;
    ec_writestate(0);
    ec_close();
}

// get input byte from given slave at given offset
uint8_t EthercatMaster::getInput(int slave, int byteOffset) const
{
    if (slave <= 0 || slave > ec_slavecount) {
        return 0;
    }

    const uint8_t* inputs = ec_slave[slave].inputs;
    if (!inputs) {
        return 0;
    }

    return inputs[byteOffset];
}

// set output byte for given slave at given offset
void EthercatMaster::setOutput(int slave, int byteOffset, uint8_t value)
{
    if (slave <= 0 || slave > ec_slavecount) {
        return;
    }

    uint8_t* outputs = ec_slave[slave].outputs;
    if (!outputs) {
        return;
    }

    outputs[byteOffset] = value;
}

// main process data exchange loop
void EthercatMaster::processLoop()
{
    constexpr int cycleTimeUs = 1000; // 1ms

    int     counter   = 0;
    int32_t targetVel = 1'000'000;
    int     slaveId   = 1;

    int32_t curVel = 0;
    int     psize  = sizeof(curVel);

    int wkc = 0;

    while (m_Running) {
        ec_send_processdata();
        m_CurrentWKC.store(ec_receive_processdata(EC_TIMEOUTRET));

        if (++counter >= 2000) {
            counter    = 0;
            targetVel *= -1;

            wkc = ec_SDOwrite(slaveId, 0x60FF, 0, FALSE,
                              sizeof(targetVel), &targetVel, EC_TIMEOUTRXM);
            if (wkc <= 0) {
                std::cerr << "Target Velocity write failed!" << std::endl;
            } else {
                std::cout << "Target Velocity set to " << targetVel << std::endl;
            }
        }

        wkc = ec_SDOread(slaveId, 0x606C, 0, FALSE,
                         &psize, &curVel, EC_TIMEOUTRXM);

        if (wkc <= 0) {
            std::cout << "Failed to read Current Velocity" << std::endl;
        } else {
            std::cout << "Current Velocity : " << curVel
                      << " [size=" << psize << " bytes]" << std::endl;
        }
        std::this_thread::sleep_for(std::chrono::microseconds(cycleTimeUs));
    }
}

// request all slaves to enter OP state
bool EthercatMaster::requestOperationalState()
{
    ec_slave[0].state = EC_STATE_OPERATIONAL;

    // send one valid process data to make outputs in slaves happy
    ec_send_processdata();
    ec_receive_processdata(EC_TIMEOUTRET);

    // request OP state for all slaves
    ec_writestate(0);

    // wait for all slaves to reach OP state
    int chk = 200;
    do {
        ec_statecheck(0, EC_STATE_OPERATIONAL, 50000);
    } while (chk-- && (ec_slave[0].state != EC_STATE_OPERATIONAL));

    // check if all slaves are in OP state
    if (ec_slave[0].state != EC_STATE_OPERATIONAL) {
        std::cout << "Failed to reach OP state" << std::endl;
        return false;
    }

    std::cout << "All slaves in OP state" << std::endl;

    return true;
}

// error handling thread
void EthercatMaster::ecatCheck()
{
    constexpr int cycleTimeUs = 10000; // 10ms

    while (m_Running) {
        // one or more slaves are not responding
        if (m_CurrentWKC.load() < m_ExpectedWKC
            || ec_group[m_CurrentGroup].docheckstate) {
            // clear check state flag
            ec_group[m_CurrentGroup].docheckstate = FALSE;
            // read state of all slaves
            ec_readstate();

            slavesCheck();

            // all slaves resumed OP state
            if (!ec_group[m_CurrentGroup].docheckstate) {
                std::cout << "OK : all slaves resumed OPERATIONAL" << std::endl;
            }
        }

        std::this_thread::sleep_for(std::chrono::microseconds(cycleTimeUs));
    }
}

// check and handle slave states
void EthercatMaster::slavesCheck()
{
    for (int i = 1; i <= ec_slavecount; ++i) {
        auto& slave = ec_slave[i];

        if (slave.group == m_CurrentGroup
            && slave.state != EC_STATE_OPERATIONAL) {
            std::cout << "Slave " << i << " state = " << slave.state << " ALStatusCode = " << slave.ALstatuscode << std::endl;

            ec_group[m_CurrentGroup].docheckstate = TRUE;

            // one of the slaves is not in OP state
            if (slave.state == (EC_STATE_SAFE_OP + EC_STATE_ERROR)) {
                std::cout << "ERROR : slave " << i << " SAFE_OP + ERROR, request ACK" << std::endl;
                // ACK the error
                slave.state = EC_STATE_PRE_OP + EC_STATE_ACK;
                ec_writestate(i);

                ec_statecheck(i, EC_STATE_PRE_OP, EC_TIMEOUTSTATE);
            } else if (slave.state == EC_STATE_INIT) {
                std::cout << "INFO : slave " << i << " INIT -> PRE_OP" << std::endl;
                slave.state = EC_STATE_PRE_OP;
                ec_writestate(i);

                ec_statecheck(i, EC_STATE_PRE_OP, EC_TIMEOUTSTATE);
            } else if (slave.state == EC_STATE_PRE_OP) {
                std::cout << "INFO : slave " << i << " PRE_OP -> SAFE_OP" << std::endl;
                slave.state = EC_STATE_SAFE_OP;
                ec_writestate(i);

                ec_statecheck(i, EC_STATE_SAFE_OP, EC_TIMEOUTSTATE);
            } else if (slave.state == EC_STATE_BOOT) {
                std::cout << "INFO : slave " << i << " BOOT -> INIT" << std::endl;
                slave.state = EC_STATE_INIT;
                ec_writestate(i);

                ec_statecheck(i, EC_STATE_INIT, EC_TIMEOUTSTATE);
            } else if (slave.state == EC_STATE_SAFE_OP) {
                std::cout << "WARNING : slave " << i << " SAFE_OP -> OPERATIONAL" << std::endl;

                // ec_send_processdata();
                // ec_receive_processdata(EC_TIMEOUTRET);

                slave.state = EC_STATE_OPERATIONAL;
                ec_writestate(i);

                ec_statecheck(i, EC_STATE_OPERATIONAL, EC_TIMEOUTSTATE);
            }
            // try to reconfigure the slave
            else if (slave.state > EC_STATE_NONE) {
                if (ec_reconfig_slave(i, EC_TIMEOUTSAFE)) {
                    slave.islost = FALSE;
                    std::cout << "MESSAGE : slave " << i << " reconfigured" << std::endl;
                }
            }
            // check for lost slave
            else if (!slave.islost) {
                ec_statecheck(i, EC_STATE_OPERATIONAL, EC_TIMEOUTRET);
                if (slave.state == EC_STATE_NONE) {
                    slave.islost = TRUE;
                    std::cout << "ERROR : slave " << i << " lost" << std::endl;
                }
            }
        }

        // slave is lost then try to recover
        if (slave.islost) {
            // check state of lost slave
            if (slave.state != EC_STATE_NONE) {
                slave.islost = FALSE;
                std::cout << "MESSAGE : slave " << i << " found" << std::endl;
                continue;
            }

            // try to recover the slave
            if (ec_recover_slave(i, EC_TIMEOUTSAFE)) {
                slave.islost = FALSE;
                std::cout << "MESSAGE : slave " << i << " recovered" << std::endl;
            }
        }
    }
}

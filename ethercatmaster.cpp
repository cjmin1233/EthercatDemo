#include "ethercatmaster.h"

#include <chrono>
#include <iostream>

#include <QDebug>

// initialize EtherCAT master
bool EthercatMaster::init(const std::string& ifname)
{
    if (!ec_init(ifname.c_str())) {
        // std  ::cerr << "ec_init failed on " << ifname << std::endl;
        qWarning() << "ec_init failed on" << QString::fromStdString(ifname);
        return false;
    }

    //std::cout << "ec_init on " << ifname << " succeeded\n";
    qDebug() << "ec_init on" << QString::fromStdString(ifname) << "succeeded";

    if (ec_config_init(FALSE) <= 0) {
        //std::cerr << "No slaves found" << std::endl;
        qWarning() << "No slaves found";
        ec_close();
        return false;
    }

    //std::cout << ec_slavecount << " slaves found\n";
    qDebug() << ec_slavecount << "slaves found";

    // map IO
    // pIOmap points to IO memory
    ec_config_map(&m_IOmap);
    // configure distributed clocks
    ec_configdc();

    //std::cout << "Slaves mapped, state to SAFE_OP\n";
    qDebug() << "Slaves mapped, state to SAFE_OP";

    // wait for all slaves to reach SAFE_OP state
    ec_statecheck(0, EC_STATE_SAFE_OP, EC_TIMEOUTSTATE * 4);

    // calculate expected WKC
    m_ExpectedWKC = (ec_group[0].outputsWKC * 2) + ec_group[0].inputsWKC;
    //std::cout << "Expected WKC: " << m_ExpectedWKC << std::endl;
    qDebug() << "Expected WKC:" << m_ExpectedWKC;

    return requestOperationalState();
}

// start process data exchange
bool EthercatMaster::start()
{
    if (m_Running) { return false; }

    m_Running      = true;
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

    while (m_Running) {
        ec_send_processdata();
        m_CurrentWKC = ec_receive_processdata(EC_TIMEOUTRET);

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
        //std::cerr << "Failed to reach OP state" << std::endl;
        qWarning() << "Failed to reach OP state";
        return false;
    }

    //std::cout << "All slaves in OP state" << std::endl;
    qDebug() << "All slaves in OP state";
    return true;
}

// error handling thread
void EthercatMaster::ecatCheck()
{
    while (m_Running) {
        // check process data WKC
        if (m_CurrentWKC < m_ExpectedWKC
            || ec_group[m_CurrentGroup].docheckstate) {
            // one or more slaves are not responding
            ec_group[m_CurrentGroup].docheckstate = FALSE;
            ec_readstate();

            slavesCheck();

            // all slaves resumed OP state
            if (!ec_group[m_CurrentGroup].docheckstate) {
                //std::cout << "OK : all slaves resumed OPERATIONAL\n";
                qDebug() << "OK : all slaves resumed OPERATIONAL";
            }
        }

        std::this_thread::sleep_for(std::chrono::microseconds(10000));
    }
}

// check and handle slave states
void EthercatMaster::slavesCheck()
{
    for (int i = 1; i <= ec_slavecount; ++i) {
        auto& slave = ec_slave[i];

        // check if slave is in current group and not in OP state
        if (slave.group == m_CurrentGroup
            && slave.state != EC_STATE_OPERATIONAL) {
            ec_group[m_CurrentGroup].docheckstate = TRUE;

            // slave not in OP state
            if (slave.state == (EC_STATE_SAFE_OP + EC_STATE_ERROR)) {
                //std::cout << "ERROR : slave " << i << " is in SAFE_OP + ERROR, attempting ack\n";
                qWarning() << "ERROR : slave" << i << "is in SAFE_OP + ERROR, attempting ack";
                slave.state = EC_STATE_SAFE_OP + EC_STATE_ACK;
                ec_writestate(i);
            }
            // slave in SAFE_OP
            else if (slave.state == EC_STATE_SAFE_OP) {
                //std::cout << "WARNING : slave " << i << " is in SAFE_OP, change to OPERATIONAL\n";
                qWarning() << "WARNING : slave" << i << "is in SAFE_OP, change to OPERATIONAL";
                slave.state = EC_STATE_OPERATIONAL;
                ec_writestate(i);
            }
            // slave unresponsive
            else if (slave.state == EC_STATE_NONE) {
                if (ec_reconfig_slave(i, 500)) {
                    slave.islost = FALSE;
                    //std::cout << "MESSAGE : slave " << i << " reconfigured\n";
                    qDebug() << "MESSAGE : slave" << i << "reconfigured";
                }
            }
            // slave lost
            else if (!slave.islost) {
                // re-check state
                ec_statecheck(i, EC_STATE_OPERATIONAL, EC_TIMEOUTRET);
                if (slave.state == EC_STATE_NONE) {
                    slave.islost = TRUE;
                    //std::cout << "ERROR : slave " << i << " lost\n";
                    qWarning() << "ERROR : slave" << i << "lost";
                }
            }
        }

        // try to recover lost slaves
        if (slave.islost) {
            if (slave.state == EC_STATE_NONE) {
                if (ec_recover_slave(i, 500)) {
                    slave.islost = FALSE;
                    //std::cout << "MESSAGE : slave " << i << " recovered" << std::endl;
                    qDebug() << "MESSAGE : slave" << i << "recovered";
                }
            } else {
                slave.islost = FALSE;
                //std::cout << "MESSAGE : slave " << i << " found\n";
                qDebug() << "MESSAGE : slave" << i << "found";
            }
        }
    }
}

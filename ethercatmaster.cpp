#include "ethercatmaster.h"

#include <QDebug>

// initialize EtherCAT master
bool EthercatMaster::init(const std::string& ifname)
{
    if (!ec_init(ifname.c_str())) {
        qWarning() << "ec_init failed on" << QString::fromStdString(ifname);
        return false;
    }

    qDebug() << "ec_init on" << QString::fromStdString(ifname) << "succeeded";

    if (ec_config_init(FALSE) <= 0) {
        qWarning() << "No slaves found";
        ec_close();
        return false;
    }

    qDebug() << ec_slavecount << "slaves found";

    // map IO
    // pIOmap points to IO memory
    ec_config_map(&m_IOmap);
    // configure distributed clocks
    ec_configdc();

    qDebug() << "Slaves mapped, state to SAFE_OP";

    // wait for all slaves to reach SAFE_OP state
    ec_statecheck(0, EC_STATE_SAFE_OP, EC_TIMEOUTSTATE * 4);

    // calculate expected WKC
    m_ExpectedWKC = (ec_group[0].outputsWKC * 2) + ec_group[0].inputsWKC;
    qDebug() << "Expected WKC:" << m_ExpectedWKC;

    return requestOperationalState();
}

// start process data exchange
bool EthercatMaster::start()
{
    if (m_Running) { return false; }

    m_Running = true;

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
        qWarning() << "Failed to reach OP state";
        return false;
    }

    qDebug() << "All slaves in OP state";
    return true;
}

static constexpr auto kMinTransitionGap = std::chrono::milliseconds(50);

// error handling thread
void EthercatMaster::ecatCheck()
{
    while (m_Running) {
        const auto now = std::chrono::steady_clock::now();

        // debouncing
        if (m_TransitionInProgress || (now - m_LastTransition) <= kMinTransitionGap) {
            continue;
        }

        // one or more slaves are not responding
        if (m_CurrentWKC < m_ExpectedWKC
            || ec_group[m_CurrentGroup].docheckstate) {
            m_TransitionInProgress = true;
            // qWarning() << "checking slaves...";

            // clear check state flag
            ec_group[m_CurrentGroup].docheckstate = FALSE;
            // read state of all slaves
            ec_readstate();

            slavesCheck();

            // all slaves resumed OP state
            if (!ec_group[m_CurrentGroup].docheckstate) {
                qDebug() << "OK : all slaves resumed OPERATIONAL";
            }

            m_LastTransition       = std::chrono::steady_clock::now();
            m_TransitionInProgress = false;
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
            // print slave state
            qWarning() << "Slave" << i << "state =" << slave.state
                       << "ALStatusCode =" << slave.ALstatuscode;

            // set to re-check all slaves
            ec_group[m_CurrentGroup].docheckstate = TRUE;

            // slave not in OP state
            if (slave.state == (EC_STATE_SAFE_OP + EC_STATE_ERROR)) {
                qWarning() << "ERROR : slave" << i << "SAFE_OP + ERROR detected, request ACK";

                // Acknowledge error and go to SAFE_OP
                slave.state = EC_STATE_SAFE_OP + EC_STATE_ACK;
                ec_writestate(i);

                ec_statecheck(i, EC_STATE_SAFE_OP, EC_TIMEOUTSTATE);
            }
            // slave in INIT : request PRE_OP
            else if (slave.state == EC_STATE_INIT) {
                qWarning() << "INFO : slave" << i << "is in INIT, request PRE_OP";
                slave.state = EC_STATE_PRE_OP;
                ec_writestate(i);

                ec_statecheck(i, EC_STATE_PRE_OP, EC_TIMEOUTSTATE);
            }
            // slave in PRE_OP : request SAFE_OP
            else if (slave.state == EC_STATE_PRE_OP) {
                qWarning() << "INFO : slave" << i << "is in PRE_OP, request SAFE_OP";
                slave.state = EC_STATE_SAFE_OP;
                ec_writestate(i);

                ec_statecheck(i, EC_STATE_SAFE_OP, EC_TIMEOUTSTATE);
            }
            // slave in SAFE_OP : request OPERATIONAL
            else if (slave.state == EC_STATE_SAFE_OP) {
                qWarning() << "WARNING : slave" << i << "is in SAFE_OP, change to OPERATIONAL";
                // send one valid process data before requesting OP
                ec_send_processdata();
                ec_receive_processdata(EC_TIMEOUTRET);

                slave.state = EC_STATE_OPERATIONAL;
                ec_writestate(i);

                ec_statecheck(i, EC_STATE_OPERATIONAL, EC_TIMEOUTSTATE);
            }
            // slave unresponsive
            else if (slave.state == EC_STATE_NONE) {
                // try to reconfigure
                if (ec_reconfig_slave(i, EC_TIMEOUTSAFE)) {
                    slave.islost = FALSE;

                    qDebug() << "MESSAGE : slave" << i << "reconfigured";
                }
            }
            // check for lost slave
            else if (!slave.islost) {
                // re-check state
                ec_statecheck(i, EC_STATE_OPERATIONAL, EC_TIMEOUTRET);
                // still unresponsive
                if (slave.state == EC_STATE_NONE) {
                    slave.islost = TRUE;

                    qWarning() << "ERROR : slave" << i << "lost";
                }
            }
        }

        // try to recover lost slaves
        if (slave.islost) {
            // check if slave has come back
            if (slave.state != EC_STATE_NONE) {
                slave.islost = FALSE;

                qDebug() << "MESSAGE : slave" << i << "found";
                continue;
            }

            // attempt recovery
            if (ec_recover_slave(i, EC_TIMEOUTSAFE)) {
                slave.islost = FALSE;

                qDebug() << "MESSAGE : slave" << i << "recovered";
            }
        }
    }
}

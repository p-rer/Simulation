/**
 * @file NgSpiceWrapper.cpp
 * @brief Implementation of C++ wrapper class for libngspice
 */

#include "NgSpiceWrapper.h"
#include <cstring>
#include <cmath>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <thread>
#include <chrono>

#ifdef _WIN32
    #include <windows.h>
    #define LOAD_LIBRARY(path) LoadLibraryA(path)
    #define GET_PROC_ADDRESS(handle, name) GetProcAddress((HMODULE)handle, name)
    #define FREE_LIBRARY(handle) FreeLibrary((HMODULE)handle)
#else
    #include <dlfcn.h>
    #define LOAD_LIBRARY(path) dlopen(path, RTLD_LAZY)
    #define GET_PROC_ADDRESS(handle, name) dlsym(handle, name)
    #define FREE_LIBRARY(handle) dlclose(handle)
#endif

namespace ngspice {

// ========== Complex Number Implementation ==========

double Complex::magnitude() const {
    return std::sqrt(real * real + imag * imag);
}

double Complex::phase() const {
    return std::atan2(imag, real);
}

// ========== SimulationController Implementation ==========

SimulationController::SimulationController()
    : state_(State::IDLE)
    , pauseRequested_(false)
    , stopRequested_(false)
    , currentTime_(0.0)
    , targetTime_(0.0)
    , timeStep_(0.0)
{
}

void SimulationController::reset() {
    std::lock_guard<std::mutex> lock(mutex_);
    state_ = State::IDLE;
    pauseRequested_ = false;
    stopRequested_ = false;
    currentTime_ = 0.0;
    targetTime_ = 0.0;
}

void SimulationController::pause() {
    pauseRequested_ = true;
    state_ = State::PAUSED;
}

void SimulationController::resume() {
    pauseRequested_ = false;
    if (state_ == State::PAUSED) {
        state_ = State::RUNNING;
    }
}

void SimulationController::stop() {
    stopRequested_ = true;
    state_ = State::STOPPED;
}

void SimulationController::setTargetTime(double time) {
    targetTime_ = time;
}

void SimulationController::setTimeStep(double step) {
    timeStep_ = step;
}

void SimulationController::updateState(State newState) {
    state_ = newState;
}

void SimulationController::updateCurrentTime(double time) {
    currentTime_ = time;
}

// ========== NgSpiceWrapper Implementation ==========

NgSpiceWrapper::NgSpiceWrapper(const std::string& libraryPath)
    : libraryHandle_(nullptr)
    , identNumber_(0)
    , simulationController_(std::make_shared<SimulationController>())
    , initialized_(false)
    , syncInitialized_(false)
    , evtInitialized_(false)
{
    if (!libraryPath.empty()) {
        loadLibrary(libraryPath);
    }
}

NgSpiceWrapper::~NgSpiceWrapper() {
    try {
        if (initialized_ && isRunning()) {
            stop();
        }
        unloadLibrary();
    } catch (...) {
        // Suppress exceptions in destructor
    }
}

NgSpiceWrapper::NgSpiceWrapper(NgSpiceWrapper&& other) noexcept
    : libraryHandle_(other.libraryHandle_)
    , identNumber_(other.identNumber_)
    , sendCharCallback_(std::move(other.sendCharCallback_))
    , sendStatCallback_(std::move(other.sendStatCallback_))
    , controlledExitCallback_(std::move(other.controlledExitCallback_))
    , sendDataCallback_(std::move(other.sendDataCallback_))
    , sendInitDataCallback_(std::move(other.sendInitDataCallback_))
    , bgThreadRunningCallback_(std::move(other.bgThreadRunningCallback_))
    , getVSRCDataCallback_(std::move(other.getVSRCDataCallback_))
    , getISRCDataCallback_(std::move(other.getISRCDataCallback_))
    , getSyncDataCallback_(std::move(other.getSyncDataCallback_))
    , simulationController_(std::move(other.simulationController_))
    , initialized_(other.initialized_)
    , syncInitialized_(other.syncInitialized_)
    , evtInitialized_(other.evtInitialized_)
{
    other.libraryHandle_ = nullptr;
    other.initialized_ = false;
    other.syncInitialized_ = false;
    other.evtInitialized_ = false;
}

NgSpiceWrapper& NgSpiceWrapper::operator=(NgSpiceWrapper&& other) noexcept {
    if (this != &other) {
        unloadLibrary();

        libraryHandle_ = other.libraryHandle_;
        identNumber_ = other.identNumber_;
        sendCharCallback_ = std::move(other.sendCharCallback_);
        sendStatCallback_ = std::move(other.sendStatCallback_);
        controlledExitCallback_ = std::move(other.controlledExitCallback_);
        sendDataCallback_ = std::move(other.sendDataCallback_);
        sendInitDataCallback_ = std::move(other.sendInitDataCallback_);
        bgThreadRunningCallback_ = std::move(other.bgThreadRunningCallback_);
        getVSRCDataCallback_ = std::move(other.getVSRCDataCallback_);
        getISRCDataCallback_ = std::move(other.getISRCDataCallback_);
        getSyncDataCallback_ = std::move(other.getSyncDataCallback_);
        simulationController_ = std::move(other.simulationController_);
        initialized_ = other.initialized_;
        syncInitialized_ = other.syncInitialized_;
        evtInitialized_ = other.evtInitialized_;

        other.libraryHandle_ = nullptr;
        other.initialized_ = false;
        other.syncInitialized_ = false;
        other.evtInitialized_ = false;
    }
    return *this;
}

// ========== Library Loading ==========

void NgSpiceWrapper::loadLibrary(const std::string& libraryPath) {
    if (libraryHandle_) {
        throw NgSpiceException("Library already loaded");
    }

    libraryHandle_ = LOAD_LIBRARY(libraryPath.c_str());
    if (!libraryHandle_) {
        throw NgSpiceException("Failed to load ngspice library: " + libraryPath);
    }
}

void NgSpiceWrapper::unloadLibrary() {
    if (libraryHandle_) {
        FREE_LIBRARY(libraryHandle_);
        libraryHandle_ = nullptr;
    }
}

void NgSpiceWrapper::checkInitialized() const {
    if (!initialized_) {
        throw NgSpiceException("NgSpice not initialized. Call initialize() first.");
    }
}

// ========== Static Callback Bridges ==========

int NgSpiceWrapper::sendCharBridge(char* str, int id, void* userData) {
    if (!userData) return 0;
    NgSpiceWrapper* wrapper = static_cast<NgSpiceWrapper*>(userData);

    if (wrapper->sendCharCallback_) {
        return wrapper->sendCharCallback_(std::string(str), id);
    }
    return 0;
}

int NgSpiceWrapper::sendStatBridge(char* str, int id, void* userData) {
    if (!userData) return 0;
    NgSpiceWrapper* wrapper = static_cast<NgSpiceWrapper*>(userData);

    if (wrapper->sendStatCallback_) {
        return wrapper->sendStatCallback_(std::string(str), id);
    }
    return 0;
}

int NgSpiceWrapper::controlledExitBridge(int status, NG_BOOL immediate,
                                        NG_BOOL quitExit, int id, void* userData) {
    if (!userData) return 0;
    NgSpiceWrapper* wrapper = static_cast<NgSpiceWrapper*>(userData);

    if (wrapper->controlledExitCallback_) {
        return wrapper->controlledExitCallback_(status, immediate, quitExit, id);
    }
    return 0;
}

int NgSpiceWrapper::sendDataBridge(pvecvaluesall vdata, int count, int id, void* userData) {
    if (!userData || !vdata) return 0;
    NgSpiceWrapper* wrapper = static_cast<NgSpiceWrapper*>(userData);

    // Update simulation time if available
    if (wrapper->simulationController_) {
        // Try to find time/scale vector
        for (int i = 0; i < vdata->veccount; ++i) {
            if (vdata->vecsa[i]->is_scale) {
                wrapper->simulationController_->updateCurrentTime(vdata->vecsa[i]->creal);
                break;
            }
        }

        // Check if we should pause based on target time
        if (wrapper->simulationController_->getTargetTime() > 0) {
            if (wrapper->simulationController_->getCurrentTime() >=
                wrapper->simulationController_->getTargetTime()) {
                wrapper->simulationController_->pause();
            }
        }
    }

    if (wrapper->sendDataCallback_) {
        SimulationDataPoint dataPoint = wrapper->convertVecValuesAll(vdata, count);
        return wrapper->sendDataCallback_(dataPoint, id);
    }
    return 0;
}

int NgSpiceWrapper::sendInitDataBridge(pvecinfoall vinfo, int id, void* userData) {
    if (!userData || !vinfo) return 0;
    NgSpiceWrapper* wrapper = static_cast<NgSpiceWrapper*>(userData);

    if (wrapper->sendInitDataCallback_) {
        PlotInfo plotInfo = wrapper->convertVecInfoAll(vinfo);
        return wrapper->sendInitDataCallback_(plotInfo, id);
    }
    return 0;
}

int NgSpiceWrapper::bgThreadRunningBridge(NG_BOOL running, int id, void* userData) {
    if (!userData) return 0;
    NgSpiceWrapper* wrapper = static_cast<NgSpiceWrapper*>(userData);

    if (wrapper->simulationController_) {
        if (running) {
            wrapper->simulationController_->updateState(SimulationController::State::RUNNING);
        } else {
            auto state = wrapper->simulationController_->getState();
            if (state == SimulationController::State::RUNNING) {
                wrapper->simulationController_->updateState(SimulationController::State::COMPLETED);
            }
        }
    }

    if (wrapper->bgThreadRunningCallback_) {
        return wrapper->bgThreadRunningCallback_(running, id);
    }
    return 0;
}

int NgSpiceWrapper::getVSRCDataBridge(double* voltage, double time, char* node,
                                     int id, void* userData) {
    if (!userData || !voltage || !node) return 1;
    NgSpiceWrapper* wrapper = static_cast<NgSpiceWrapper*>(userData);

    if (wrapper->getVSRCDataCallback_) {
        return wrapper->getVSRCDataCallback_(*voltage, time, std::string(node), id);
    }
    return 1;
}

int NgSpiceWrapper::getISRCDataBridge(double* current, double time, char* node,
                                     int id, void* userData) {
    if (!userData || !current || !node) return 1;
    NgSpiceWrapper* wrapper = static_cast<NgSpiceWrapper*>(userData);

    if (wrapper->getISRCDataCallback_) {
        return wrapper->getISRCDataCallback_(*current, time, std::string(node), id);
    }
    return 1;
}

int NgSpiceWrapper::getSyncDataBridge(double time, double* delta, double olddelta,
                                     int redostep, int id, int location, void* userData) {
    if (!userData || !delta) return 0;
    NgSpiceWrapper* wrapper = static_cast<NgSpiceWrapper*>(userData);

    // Check if simulation should be paused or stopped
    if (wrapper->simulationController_) {
        if (wrapper->simulationController_->isStopRequested()) {
            return -1; // Signal to stop
        }

        if (wrapper->simulationController_->isPauseRequested()) {
            // Wait until resumed
            while (wrapper->simulationController_->isPauseRequested() &&
                   !wrapper->simulationController_->isStopRequested()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
            }

            if (wrapper->simulationController_->isStopRequested()) {
                return -1;
            }
        }
    }

    if (wrapper->getSyncDataCallback_) {
        return wrapper->getSyncDataCallback_(time, *delta, olddelta, redostep, id, location);
    }
    return 0;
}

#ifdef XSPICE
int NgSpiceWrapper::sendEvtDataBridge(int nodeIndex, double step, double dvalue,
                                     char* svalue, void* pvalue, int plen,
                                     int mode, int id, void* userData) {
    if (!userData) return 0;
    NgSpiceWrapper* wrapper = static_cast<NgSpiceWrapper*>(userData);

    if (wrapper->sendEvtDataCallback_) {
        std::string sval = svalue ? std::string(svalue) : "";
        return wrapper->sendEvtDataCallback_(nodeIndex, step, dvalue, sval,
                                             pvalue, plen, mode, id);
    }
    return 0;
}

int NgSpiceWrapper::sendInitEvtDataBridge(int nodeIndex, int maxIndex, char* nodeName,
                                         char* udnName, int id, void* userData) {
    if (!userData) return 0;
    NgSpiceWrapper* wrapper = static_cast<NgSpiceWrapper*>(userData);

    if (wrapper->sendInitEvtDataCallback_) {
        std::string nName = nodeName ? std::string(nodeName) : "";
        std::string uName = udnName ? std::string(udnName) : "";
        return wrapper->sendInitEvtDataCallback_(nodeIndex, maxIndex, nName, uName, id);
    }
    return 0;
}

int NgSpiceWrapper::sendRawEvtDataBridge(double eventTime, void* nodeValue,
                                        void* userData, int last) {
    if (!userData) return 0;
    NgSpiceWrapper* wrapper = static_cast<NgSpiceWrapper*>(userData);

    if (wrapper->sendRawEvtDataCallback_) {
        return wrapper->sendRawEvtDataCallback_(eventTime, nodeValue, last);
    }
    return 0;
}
#endif

// ========== Data Conversion Helpers ==========

SimulationDataPoint NgSpiceWrapper::convertVecValuesAll(pvecvaluesall vdata, int count) {
    SimulationDataPoint dataPoint;

    if (!vdata) return dataPoint;

    dataPoint.vectorCount = vdata->veccount;
    dataPoint.vectorIndex = vdata->vecindex;

    for (int i = 0; i < vdata->veccount; ++i) {
        if (vdata->vecsa[i]) {
            VectorValues vec;
            vec.name = vdata->vecsa[i]->name ? std::string(vdata->vecsa[i]->name) : "";
            vec.value = Complex(vdata->vecsa[i]->creal, vdata->vecsa[i]->cimag);
            vec.isScale = vdata->vecsa[i]->is_scale;
            vec.isComplex = vdata->vecsa[i]->is_complex;
            dataPoint.values.push_back(vec);
        }
    }

    return dataPoint;
}

PlotInfo NgSpiceWrapper::convertVecInfoAll(pvecinfoall vinfo) {
    PlotInfo plotInfo;

    if (!vinfo) return plotInfo;

    plotInfo.name = vinfo->name ? std::string(vinfo->name) : "";
    plotInfo.title = vinfo->title ? std::string(vinfo->title) : "";
    plotInfo.date = vinfo->date ? std::string(vinfo->date) : "";
    plotInfo.type = vinfo->type ? std::string(vinfo->type) : "";

    for (int i = 0; i < vinfo->veccount; ++i) {
        if (vinfo->vecs[i]) {
            VectorInfo vec;
            vec.name = vinfo->vecs[i]->vecname ? std::string(vinfo->vecs[i]->vecname) : "";
            vec.isComplex = !vinfo->vecs[i]->is_real;
            plotInfo.vectors.push_back(vec);
        }
    }

    return plotInfo;
}

// ========== Initialization ==========

void NgSpiceWrapper::setNoSpinit() {
    if (ngSpice_nospinit() != 0) {
        throw NgSpiceException("Failed to set no_spinit flag");
    }
}

void NgSpiceWrapper::setNoSpiceinit() {
    if (ngSpice_nospiceinit() != 0) {
        throw NgSpiceException("Failed to set no_spiceinit flag");
    }
}

void NgSpiceWrapper::initialize(SendCharCallback printfcn,
                               SendStatCallback statfcn,
                               ControlledExitCallback ngexit,
                               SendDataCallback sdata,
                               SendInitDataCallback sinitdata,
                               BGThreadRunningCallback bgtrun) {
    if (initialized_) {
        throw NgSpiceException("NgSpice already initialized");
    }

    sendCharCallback_ = printfcn;
    sendStatCallback_ = statfcn;
    controlledExitCallback_ = ngexit;
    sendDataCallback_ = sdata;
    sendInitDataCallback_ = sinitdata;
    bgThreadRunningCallback_ = bgtrun;

    SendChar* pchar = printfcn ? sendCharBridge : nullptr;
    SendStat* pstat = statfcn ? sendStatBridge : nullptr;
    ControlledExit* pexit = ngexit ? controlledExitBridge : nullptr;
    SendData* psdata = sdata ? sendDataBridge : nullptr;
    SendInitData* psinitdata = sinitdata ? sendInitDataBridge : nullptr;
    BGThreadRunning* pbgtrun = bgtrun ? bgThreadRunningBridge : nullptr;

    int result = ngSpice_Init(pchar, pstat, pexit, psdata, psinitdata, pbgtrun, this);

    if (result != 0) {
        throw NgSpiceException("Failed to initialize ngSpice");
    }

    initialized_ = true;
}

void NgSpiceWrapper::initializeSync(GetVSRCDataCallback vsrcdat,
                                   GetISRCDataCallback isrcdat,
                                   GetSyncDataCallback syncdat) {
    checkInitialized();

    getVSRCDataCallback_ = vsrcdat;
    getISRCDataCallback_ = isrcdat;
    getSyncDataCallback_ = syncdat;

    GetVSRCData* pvsrc = vsrcdat ? getVSRCDataBridge : nullptr;
    GetISRCData* pisrc = isrcdat ? getISRCDataBridge : nullptr;
    GetSyncData* psync = syncdat ? getSyncDataBridge : nullptr;

    int result = ngSpice_Init_Sync(pvsrc, pisrc, psync, &identNumber_, this);

    if (result != 0) {
        throw NgSpiceException("Failed to initialize synchronization");
    }

    syncInitialized_ = true;
}

#ifdef XSPICE
void NgSpiceWrapper::initializeEvt(SendEvtDataCallback sevtdata,
                                  SendInitEvtDataCallback sinitevtdata) {
    checkInitialized();

    sendEvtDataCallback_ = sevtdata;
    sendInitEvtDataCallback_ = sinitevtdata;

    SendEvtData* pevt = sevtdata ? sendEvtDataBridge : nullptr;
    SendInitEvtData* pinitevt = sinitevtdata ? sendInitEvtDataBridge : nullptr;

    int result = ngSpice_Init_Evt(pevt, pinitevt, this);

    if (result != 0) {
        throw NgSpiceException("Failed to initialize XSPICE events");
    }

    evtInitialized_ = true;
}

int NgSpiceWrapper::setRawEvtCallback(const std::string& nodeName,
                                     SendRawEvtDataCallback callback) {
    checkInitialized();

    sendRawEvtDataCallback_ = callback;
    SendRawEvtData* prawevt = callback ? sendRawEvtDataBridge : nullptr;

    return ngSpice_Raw_Evt(nodeName.c_str(), prawevt, this);
}

int NgSpiceWrapper::decodeEvt(void* evt, int type, double* plotVal, const char** printVal) {
    checkInitialized();
    return ngSpice_Decode_Evt(evt, type, plotVal, printVal);
}
#endif

// ========== Circuit Management ==========

void NgSpiceWrapper::loadCircuit(const std::vector<std::string>& circuit) {
    checkInitialized();

    if (circuit.empty()) {
        throw NgSpiceException("Circuit is empty");
    }

    // Create null-terminated array of char*
    std::vector<char*> circArray;
    std::vector<std::string> circuitCopy = circuit;

    // Ensure last line is .end if not present
    bool hasEnd = false;
    for (const auto& line : circuit) {
        std::string lower = line;
        std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
        if (lower.find(".end") != std::string::npos) {
            hasEnd = true;
            break;
        }
    }

    if (!hasEnd) {
        circuitCopy.push_back(".end");
    }

    for (auto& line : circuitCopy) {
        circArray.push_back(const_cast<char*>(line.c_str()));
    }
    circArray.push_back(nullptr);

    int result = ngSpice_Circ(circArray.data());

    if (result != 0) {
        throw NgSpiceException("Failed to load circuit");
    }
}

void NgSpiceWrapper::loadCircuitFromFile(const std::string& filename) {
    std::ifstream file(filename);
    if (!file.is_open()) {
        throw NgSpiceException("Failed to open circuit file: " + filename);
    }

    std::vector<std::string> circuit;
    std::string line;

    while (std::getline(file, line)) {
        // Remove trailing whitespace and comments
        size_t commentPos = line.find('*');
        if (commentPos != std::string::npos) {
            line = line.substr(0, commentPos);
        }

        // Trim whitespace
        line.erase(line.find_last_not_of(" \t\r\n") + 1);

        if (!line.empty()) {
            circuit.push_back(line);
        }
    }

    loadCircuit(circuit);
}

void NgSpiceWrapper::command(const std::string& command) {
    checkInitialized();

    int result = ngSpice_Command(const_cast<char*>(command.c_str()));

    if (result != 0) {
        throw NgSpiceException("Command failed: " + command);
    }
}

void NgSpiceWrapper::commands(const std::vector<std::string>& commands) {
    for (const auto& cmd : commands) {
        command(cmd);
    }
}

// ========== Simulation Control ==========

void NgSpiceWrapper::run() {
    checkInitialized();
    simulationController_->reset();
    simulationController_->updateState(SimulationController::State::RUNNING);
    command("run");
}

void NgSpiceWrapper::runBackground() {
    checkInitialized();
    simulationController_->reset();
    simulationController_->updateState(SimulationController::State::RUNNING);
    command("bg_run");
}

void NgSpiceWrapper::runTo(double targetTime, bool blocking) {
    checkInitialized();

    simulationController_->setTargetTime(targetTime);

    if (blocking) {
        // Start simulation
        runBackground();

        // Wait until target time is reached or simulation completes
        while (isRunning()) {
            double currentTime = simulationController_->getCurrentTime();
            if (currentTime >= targetTime) {
                pause();
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    } else {
        runBackground();
    }
}

void NgSpiceWrapper::runFor(double duration, bool blocking) {
    double currentTime = simulationController_->getCurrentTime();
    runTo(currentTime + duration, blocking);
}

void NgSpiceWrapper::pause() {
    simulationController_->pause();
    // Note: Actual pausing happens in getSyncDataBridge
}

void NgSpiceWrapper::resume() {
    simulationController_->resume();
}

void NgSpiceWrapper::stop() {
    simulationController_->stop();
    command("stop");
}

bool NgSpiceWrapper::isRunning() const {
    if (!initialized_) return false;
    return ngSpice_running();
}

double NgSpiceWrapper::getCurrentTime() const {
    return simulationController_->getCurrentTime();
}

bool NgSpiceWrapper::setBreakpoint(double time) {
    checkInitialized();
    return ngSpice_SetBkpt(time);
}

// ========== Data Access ==========

std::string NgSpiceWrapper::getCurrentPlot() const {
    checkInitialized();

    char* plot = ngSpice_CurPlot();
    return plot ? std::string(plot) : "";
}

std::vector<std::string> NgSpiceWrapper::getAllPlots() const {
    checkInitialized();

    std::vector<std::string> plots;
    char** plotArray = ngSpice_AllPlots();

    if (plotArray) {
        for (int i = 0; plotArray[i]; ++i) {
            plots.push_back(std::string(plotArray[i]));
        }
    }

    return plots;
}

std::vector<std::string> NgSpiceWrapper::getAllVectors(const std::string& plotName) const {
    checkInitialized();

    std::vector<std::string> vectors;
    char** vecArray = ngSpice_AllVecs(const_cast<char*>(plotName.c_str()));

    if (vecArray) {
        for (int i = 0; vecArray[i]; ++i) {
            vectors.push_back(std::string(vecArray[i]));
        }
    }

    return vectors;
}

VectorInfo NgSpiceWrapper::getVectorInfo(const std::string& vectorName) {
    checkInitialized();

    pvector_info vecInfo = ngGet_Vec_Info(const_cast<char*>(vectorName.c_str()));

    if (!vecInfo) {
        throw NgSpiceException("Vector not found: " + vectorName);
    }

    VectorInfo info;
    info.name = vecInfo->v_name ? std::string(vecInfo->v_name) : "";
    info.type = vecInfo->v_type;
    info.flags = vecInfo->v_flags;

    if (vecInfo->v_compdata) {
        info.isComplex = true;
        for (int i = 0; i < vecInfo->v_length; ++i) {
            info.complexData.push_back(Complex(vecInfo->v_compdata[i]));
        }
    } else if (vecInfo->v_realdata) {
        info.isComplex = false;
        for (int i = 0; i < vecInfo->v_length; ++i) {
            info.realData.push_back(vecInfo->v_realdata[i]);
        }
    }

    return info;
}

PlotInfo NgSpiceWrapper::getPlotInfo(const std::string& plotName) {
    std::string pname = plotName.empty() ? getCurrentPlot() : plotName;
    std::vector<std::string> vecNames = getAllVectors(pname);

    PlotInfo info;
    info.name = pname;

    for (const auto& vecName : vecNames) {
        try {
            info.vectors.push_back(getVectorInfo(pname + "." + vecName));
        } catch (...) {
            // Skip vectors that can't be retrieved
        }
    }

    return info;
}

#ifdef XSPICE
std::string NgSpiceWrapper::setInputPath(const std::string& path) {
    checkInitialized();

    const char* result = ngCM_Input_Path(path.empty() ? nullptr : path.c_str());
    return result ? std::string(result) : "";
}

EventNodeInfo NgSpiceWrapper::getEventNodeInfo(const std::string& nodeName) {
    checkInitialized();

    pevt_shared_data evtData = ngGet_Evt_NodeInfo(const_cast<char*>(nodeName.c_str()));

    EventNodeInfo info;
    if (evtData && evtData->evt_dect) {
        for (int i = 0; i < evtData->num_steps; ++i) {
            if (evtData->evt_dect[i]) {
                EventData data;
                data.dcop = evtData->evt_dect[i]->dcop;
                data.step = evtData->evt_dect[i]->step;
                data.nodeValue = evtData->evt_dect[i]->node_value ?
                                std::string(evtData->evt_dect[i]->node_value) : "";
                info.data.push_back(data);
            }
        }
    }

    return info;
}

std::vector<std::string> NgSpiceWrapper::getAllEventNodes() {
    checkInitialized();

    std::vector<std::string> nodes;
    char** nodeArray = ngSpice_AllEvtNodes();

    if (nodeArray) {
        for (int i = 0; nodeArray[i]; ++i) {
            nodes.push_back(std::string(nodeArray[i]));
        }
    }

    return nodes;
}
#endif

// ========== Memory Management ==========

void NgSpiceWrapper::lockRealloc() {
    checkInitialized();

    if (ngSpice_LockRealloc() != 0) {
        throw NgSpiceException("Failed to lock realloc");
    }
}

void NgSpiceWrapper::unlockRealloc() {
    checkInitialized();

    if (ngSpice_UnlockRealloc() != 0) {
        throw NgSpiceException("Failed to unlock realloc");
    }
}

void NgSpiceWrapper::reset() {
    if (initialized_) {
        simulationController_->reset();

        if (ngSpice_Reset() != 0) {
            throw NgSpiceException("Failed to reset ngSpice");
        }
    }
}

} // namespace ngspice
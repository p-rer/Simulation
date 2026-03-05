/**
 * @file NgSpiceWrapper.h
 * @brief C++ wrapper class for libngspice shared library
 * @author Auto-generated wrapper
 * @date 2025
 *
 * This wrapper provides a comprehensive C++ interface to ngspice functionality,
 * including support for incremental simulation control.
 */

#ifndef NGSPICE_WRAPPER_H
#define NGSPICE_WRAPPER_H

#include <ngspice/sharedspice.h>
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <functional>
#include <mutex>
#include <atomic>
#include <exception>

namespace ngspice {

/**
 * @brief Exception class for NgSpice errors
 */
class NgSpiceException : public std::exception {
private:
    std::string message_;

public:
    explicit NgSpiceException(const std::string& msg) : message_(msg) {}
    virtual const char* what() const noexcept override {
        return message_.c_str();
    }
};

/**
 * @brief Complex number wrapper
 */
struct Complex {
    double real;
    double imag;

    Complex(double r = 0.0, double i = 0.0) : real(r), imag(i) {}
    Complex(const ngcomplex_t& nc) : real(nc.cx_real), imag(nc.cx_imag) {}

    double magnitude() const;
    double phase() const;
};

/**
 * @brief Vector information structure
 */
struct VectorInfo {
    std::string name;
    int type;
    short flags;
    std::vector<double> realData;
    std::vector<Complex> complexData;
    bool isComplex;

    VectorInfo() : type(0), flags(0), isComplex(false) {}
};

/**
 * @brief Vector values at a specific time point
 */
struct VectorValues {
    std::string name;
    Complex value;
    bool isScale;
    bool isComplex;

    VectorValues() : isScale(false), isComplex(false) {}
};

/**
 * @brief All vector values at a specific simulation step
 */
struct SimulationDataPoint {
    int vectorCount;
    int vectorIndex;
    std::vector<VectorValues> values;
};

/**
 * @brief Plot information
 */
struct PlotInfo {
    std::string name;
    std::string title;
    std::string date;
    std::string type;
    std::vector<VectorInfo> vectors;
};

#ifdef XSPICE
/**
 * @brief Event node data point
 */
struct EventData {
    int dcop;
    double step;
    std::string nodeValue;
};

/**
 * @brief Event node information
 */
struct EventNodeInfo {
    std::vector<EventData> data;
};
#endif

/**
 * @brief Simulation control for incremental execution
 */
class SimulationController {
public:
    enum class State {
        IDLE,
        RUNNING,
        PAUSED,
        STOPPED,
        COMPLETED,
        ERROR
    };

private:
    std::atomic<State> state_;
    std::atomic<bool> pauseRequested_;
    std::atomic<bool> stopRequested_;
    std::atomic<double> currentTime_;
    std::atomic<double> targetTime_;
    double timeStep_;
    std::mutex mutex_;

public:
    SimulationController();

    void reset();
    void pause();
    void resume();
    void stop();
    void setTargetTime(double time);
    void setTimeStep(double step);

    State getState() const { return state_; }
    double getCurrentTime() const { return currentTime_; }
    double getTargetTime() const { return targetTime_; }
    bool isPauseRequested() const { return pauseRequested_; }
    bool isStopRequested() const { return stopRequested_; }

    void updateState(State newState);
    void updateCurrentTime(double time);

    friend class NgSpiceWrapper;
};

/**
 * @brief Main NgSpice wrapper class
 */
class NgSpiceWrapper {
public:
    // Callback function types
    using SendCharCallback = std::function<int(const std::string&, int)>;
    using SendStatCallback = std::function<int(const std::string&, int)>;
    using ControlledExitCallback = std::function<int(int, bool, bool, int)>;
    using SendDataCallback = std::function<int(const SimulationDataPoint&, int)>;
    using SendInitDataCallback = std::function<int(const PlotInfo&, int)>;
    using BGThreadRunningCallback = std::function<int(bool, int)>;

    // Synchronization callbacks
    using GetVSRCDataCallback = std::function<int(double&, double, const std::string&, int)>;
    using GetISRCDataCallback = std::function<int(double&, double, const std::string&, int)>;
    using GetSyncDataCallback = std::function<int(double, double&, double, int, int, int)>;

#ifdef XSPICE
    // XSPICE callbacks
    using SendEvtDataCallback = std::function<int(int, double, double, const std::string&,
                                                   void*, int, int, int)>;
    using SendInitEvtDataCallback = std::function<int(int, int, const std::string&,
                                                      const std::string&, int)>;
    using SendRawEvtDataCallback = std::function<int(double, void*, int)>;
#endif

private:
    // Library handle
    void* libraryHandle_;

    // Identification number
    int identNumber_;

    // Callback storage
    SendCharCallback sendCharCallback_;
    SendStatCallback sendStatCallback_;
    ControlledExitCallback controlledExitCallback_;
    SendDataCallback sendDataCallback_;
    SendInitDataCallback sendInitDataCallback_;
    BGThreadRunningCallback bgThreadRunningCallback_;

    GetVSRCDataCallback getVSRCDataCallback_;
    GetISRCDataCallback getISRCDataCallback_;
    GetSyncDataCallback getSyncDataCallback_;

#ifdef XSPICE
    SendEvtDataCallback sendEvtDataCallback_;
    SendInitEvtDataCallback sendInitEvtDataCallback_;
    SendRawEvtDataCallback sendRawEvtDataCallback_;
#endif

    // Simulation controller
    std::shared_ptr<SimulationController> simulationController_;

    // Thread safety
    mutable std::mutex mutex_;

    // Initialization flags
    bool initialized_;
    bool syncInitialized_;
    bool evtInitialized_;

    // Static callback bridges (required for C interface)
    static int sendCharBridge(char* str, int id, void* userData);
    static int sendStatBridge(char* str, int id, void* userData);
    static int controlledExitBridge(int status, NG_BOOL immediate,
                                     NG_BOOL quitExit, int id, void* userData);
    static int sendDataBridge(pvecvaluesall vdata, int count, int id, void* userData);
    static int sendInitDataBridge(pvecinfoall vinfo, int id, void* userData);
    static int bgThreadRunningBridge(NG_BOOL running, int id, void* userData);

    static int getVSRCDataBridge(double* voltage, double time, char* node,
                                 int id, void* userData);
    static int getISRCDataBridge(double* current, double time, char* node,
                                 int id, void* userData);
    static int getSyncDataBridge(double time, double* delta, double olddelta,
                                 int redostep, int id, int location, void* userData);

#ifdef XSPICE
    static int sendEvtDataBridge(int nodeIndex, double step, double dvalue,
                                 char* svalue, void* pvalue, int plen,
                                 int mode, int id, void* userData);
    static int sendInitEvtDataBridge(int nodeIndex, int maxIndex, char* nodeName,
                                     char* udnName, int id, void* userData);
    static int sendRawEvtDataBridge(double eventTime, void* nodeValue,
                                    void* userData, int last);
#endif

    // Helper methods
    void loadLibrary(const std::string& libraryPath);
    void unloadLibrary();
    void checkInitialized() const;
    SimulationDataPoint convertVecValuesAll(pvecvaluesall vdata, int count);
    PlotInfo convertVecInfoAll(pvecinfoall vinfo);

public:
    /**
     * @brief Constructor
     * @param libraryPath Path to ngspice shared library (optional)
     */
    explicit NgSpiceWrapper(const std::string& libraryPath = "");

    /**
     * @brief Destructor
     */
    ~NgSpiceWrapper();

    // Prevent copying
    NgSpiceWrapper(const NgSpiceWrapper&) = delete;
    NgSpiceWrapper& operator=(const NgSpiceWrapper&) = delete;

    // Allow moving
    NgSpiceWrapper(NgSpiceWrapper&& other) noexcept;
    NgSpiceWrapper& operator=(NgSpiceWrapper&& other) noexcept;

    // ========== Initialization ==========

    /**
     * @brief Disable reading spinit file
     */
    void setNoSpinit();

    /**
     * @brief Disable reading .spiceinit file
     */
    void setNoSpiceinit();

    /**
     * @brief Initialize ngspice with callbacks
     * @param printfcn Character output callback
     * @param statfcn Status callback
     * @param ngexit Controlled exit callback
     * @param sdata Data output callback
     * @param sinitdata Initialization data callback
     * @param bgtrun Background thread running callback
     */
    void initialize(SendCharCallback printfcn = nullptr,
                   SendStatCallback statfcn = nullptr,
                   ControlledExitCallback ngexit = nullptr,
                   SendDataCallback sdata = nullptr,
                   SendInitDataCallback sinitdata = nullptr,
                   BGThreadRunningCallback bgtrun = nullptr);

    /**
     * @brief Initialize synchronization callbacks
     * @param vsrcdat Voltage source data callback
     * @param isrcdat Current source data callback
     * @param syncdat Synchronization callback
     */
    void initializeSync(GetVSRCDataCallback vsrcdat = nullptr,
                       GetISRCDataCallback isrcdat = nullptr,
                       GetSyncDataCallback syncdat = nullptr);

#ifdef XSPICE
    /**
     * @brief Initialize XSPICE event callbacks
     * @param sevtdata Event data callback
     * @param sinitevtdata Event initialization callback
     */
    void initializeEvt(SendEvtDataCallback sevtdata = nullptr,
                      SendInitEvtDataCallback sinitevtdata = nullptr);

    /**
     * @brief Set raw event callback for a specific node
     * @param nodeName Event node name
     * @param callback Raw event callback
     * @return Node type index or -1 on error
     */
    int setRawEvtCallback(const std::string& nodeName, SendRawEvtDataCallback callback);

    /**
     * @brief Decode event node data
     * @param evt Event data pointer
     * @param type Node type index
     * @param plotVal Output plot value
     * @param printVal Output print string
     * @return 0 on success
     */
    int decodeEvt(void* evt, int type, double* plotVal, const char** printVal);
#endif

    // ========== Circuit Management ==========

    /**
     * @brief Load circuit from array of strings
     * @param circuit Vector of circuit lines (netlist)
     */
    void loadCircuit(const std::vector<std::string>& circuit);

    /**
     * @brief Load circuit from file
     * @param filename Path to circuit file
     */
    void loadCircuitFromFile(const std::string& filename);

    /**
     * @brief Execute ngspice command
     * @param command Command string
     */
    void command(const std::string& command);

    /**
     * @brief Execute multiple commands
     * @param commands Vector of command strings
     */
    void commands(const std::vector<std::string>& commands);

    // ========== Simulation Control ==========

    /**
     * @brief Run simulation (blocking)
     */
    void run();

    /**
     * @brief Run simulation in background thread
     */
    void runBackground();

    /**
     * @brief Run simulation to a specific time point
     * @param targetTime Target simulation time
     * @param blocking If true, block until target time is reached
     */
    void runTo(double targetTime, bool blocking = true);

    /**
     * @brief Run simulation for a specific duration
     * @param duration Duration to simulate
     * @param blocking If true, block until duration is complete
     */
    void runFor(double duration, bool blocking = true);

    /**
     * @brief Pause simulation
     */
    void pause();

    /**
     * @brief Resume paused simulation
     */
    void resume();

    /**
     * @brief Stop simulation
     */
    void stop();

    /**
     * @brief Check if simulation is running
     * @return True if running
     */
    bool isRunning() const;

    /**
     * @brief Get current simulation time
     * @return Current time
     */
    double getCurrentTime() const;

    /**
     * @brief Set breakpoint at specific time
     * @param time Breakpoint time
     * @return True if successful
     */
    bool setBreakpoint(double time);

    // ========== Data Access ==========

    /**
     * @brief Get current plot name
     * @return Plot name
     */
    std::string getCurrentPlot() const;

    /**
     * @brief Get all plot names
     * @return Vector of plot names
     */
    std::vector<std::string> getAllPlots() const;

    /**
     * @brief Get all vector names in a plot
     * @param plotName Plot name
     * @return Vector of vector names
     */
    std::vector<std::string> getAllVectors(const std::string& plotName) const;

    /**
     * @brief Get vector information
     * @param vectorName Vector name (can include plot name)
     * @return Vector information
     */
    VectorInfo getVectorInfo(const std::string& vectorName);

    /**
     * @brief Get plot information
     * @param plotName Plot name (empty for current plot)
     * @return Plot information with all vectors
     */
    PlotInfo getPlotInfo(const std::string& plotName = "");

#ifdef XSPICE
    /**
     * @brief Set input path for XSPICE code models
     * @param path Input path (NULL to query current path)
     * @return Current input path
     */
    std::string setInputPath(const std::string& path);

    /**
     * @brief Get event node information
     * @param nodeName Event node name
     * @return Event node information
     */
    EventNodeInfo getEventNodeInfo(const std::string& nodeName);

    /**
     * @brief Get all event node names
     * @return Vector of event node names
     */
    std::vector<std::string> getAllEventNodes();
#endif

    // ========== Memory Management ==========

    /**
     * @brief Lock vector reallocation during simulation
     */
    void lockRealloc();

    /**
     * @brief Unlock vector reallocation
     */
    void unlockRealloc();

    /**
     * @brief Reset ngspice state
     */
    void reset();

    // ========== Utility Methods ==========

    /**
     * @brief Get simulation controller
     * @return Shared pointer to simulation controller
     */
    std::shared_ptr<SimulationController> getSimulationController() {
        return simulationController_;
    }

    /**
     * @brief Get identification number
     * @return ID number
     */
    int getIdentNumber() const { return identNumber_; }

    /**
     * @brief Set identification number
     * @param id ID number
     */
    void setIdentNumber(int id) { identNumber_ = id; }

    /**
     * @brief Check if initialized
     * @return True if initialized
     */
    bool isInitialized() const { return initialized_; }
};

} // namespace ngspice

#endif // NGSPICE_WRAPPER_H
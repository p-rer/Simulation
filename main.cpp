/**
 * @file main.cpp
 * @brief シミュレーションのロジック部
 */

#include "NgSpiceWrapper.h"
#include <iostream>
#include <fstream>
#include <cmath>

using namespace ngspice;

/* ===== 制御状態 ===== */
struct ControlState {
    double lastTime = 0.0;
    double gateV    = 0.0;
};

static ControlState g_ctrl;

/* ===== メインシミュレーション ===== */
void basicSimulation() {
    try {
        NgSpiceWrapper ngspice;

        /* ---- メッセージコールバック ---- */
        ngspice.initialize(
            [](const std::string& msg, int) -> int {
                std::cout << msg << std::endl;
                return 0;
            },
            [](const std::string& status, int) -> int {
                std::cout << status << std::endl;
                return 0;
            }
        );

        /* ---- external source（MOSFET ゲート） ---- */
        ngspice.initializeSync(
            [](double& voltage,
               double time,
               const std::string& srcName,
               int) -> int {

                if (srcName == "vgate") {
                    const double pwmFreq = 50e3;
                    const double period  = 1.0 / pwmFreq;

                    /* 起動 5ms で duty を 0.05 → 0.4 */
                    double duty;
                    if (time < 5e-3) {
                        duty = 0.05 + (0.35 * time / 5e-3);
                    } else {
                        duty = 0.4;
                    }

                    const double phase = std::fmod(time, period);
                    g_ctrl.gateV = (phase < period * duty) ? 5.0 : 0.0;

                    voltage = g_ctrl.gateV;
                    g_ctrl.lastTime = time;
                    return 0;
                }
                return 1;
            },
            nullptr,
            nullptr
        );

        /* ---- 回路 ---- */
        std::vector<std::string> circuit = {
            "Boost Rectifier with External Gate Drive",

            "* AC source",
            "Vac ac 0 SIN(0 141 50)",

            "* Bridge rectifier",
            "D1 ac p D",
            "D2 0  p D",
            "D3 ac n D",
            "D4 0  n D",

            "* Boost stage",
            "L1 p sw 2m",
            "M1 sw 0 gate 0 NMOS",
            "D5 sw out D",
            "Cout out 0 470u",

            "* Current sense voltage source",
            "Vmeas out out2 0",
            "Rload out2 0 400",

            "* External gate source",
            "Vgate gate 0 DC 0 external",

            "* Models",
            ".model D D",
            ".model NMOS NMOS (VTO=3 KP=1)",

            "* Transient",
            ".tran 1u 40m",

            ".end"
        };

        ngspice.loadCircuit(circuit);
        ngspice.run();

        /* ---- データ取得 ---- */
        const std::string plot = ngspice.getCurrentPlot();

        const auto time = ngspice.getVectorInfo(plot + ".time").realData;
        const auto vaci = ngspice.getVectorInfo(plot + ".i(Vac)").realData;
        const auto vout = ngspice.getVectorInfo(plot + ".v(out)").realData;
        const auto iout = ngspice.getVectorInfo(plot + ".i(Vmeas)").realData;

        const size_t n = time.size();
        if (vaci.size() != n || vout.size() != n || iout.size() != n) {
            throw NgSpiceException("vector size mismatch");
        }

        /* ---- 間引き CSV ---- */
        std::ofstream ofs("result.csv", std::ios::trunc);
        if (!ofs) {
            throw NgSpiceException("failed to open result.csv");
        }

        ofs << "time[s],iac[A],vout[V],iout[A]\n";

        const size_t stride = 50; /* 1us step → 約50us */
        for (size_t i = 0; i < n; i += stride) {
            ofs << time[i] << ","
                << vaci[i] << ","
                << vout[i] << ","
                << iout[i] << "\n";
        }

        ofs.close();

        std::cout << "CSV written: result.csv" << std::endl;

    } catch (const NgSpiceException& e) {
        std::cerr << "Error: " << e.what() << std::endl;
    }
}

int main() {
    basicSimulation();
    return 0;
}

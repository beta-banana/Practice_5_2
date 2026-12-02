#pragma once
#include "network.h"
#include "telemetryhub.h"
#include "flightlogger.h"
#include "mapprovider.h"
#include <QMainWindow>
#include <memory>
class FlightMap;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineSeries;
class QListWidget;
class QPushButton;
class QTableWidget;
class QValueAxis;
namespace Ui { class MainWindow; }
class MainWindow final : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(quint16 listenPort = 14540, QWidget *parent = nullptr);
    ~MainWindow() override;
    void startDemo();
    quint16 localPort() const { return network_.localPort(); }
private:
    void buildUi();
    bool openChannel();
    void updateFleet();
    void updateStatus();
    void resetPlots();
    void updateFilterPlot();
    void showLog(const LogRecord &record);
    std::unique_ptr<Ui::MainWindow> ui_;
    TelemetryModel telemetry_;
    MavlinkManager network_{telemetry_};
    UavSimulator first_{1}, second_{2};
    TelemetryHub hub_;
    FlightLogger logger_;
    OfflineTileProvider offline_;
    NetworkTileProvider online_;
    quint16 listenPort_;
    QTableWidget *fleet_ = nullptr;
    QListWidget *journal_ = nullptr;
    QLabel *status_ = nullptr, *metrics_ = nullptr, *rms_ = nullptr, *command_ = nullptr, *socketStatus_ = nullptr;
    QPushButton *channel_ = nullptr, *takeoff_ = nullptr, *land_ = nullptr;
    QDoubleSpinBox *target_ = nullptr;
    QComboBox *filter_ = nullptr;
    FlightMap *map_ = nullptr;
    QLineSeries *raw_ = nullptr, *exponential_ = nullptr, *kalman_ = nullptr;
    QLineSeries *gyro_ = nullptr, *accel_ = nullptr, *roll_ = nullptr;
    QValueAxis *heightTime_ = nullptr, *heightAxis_ = nullptr, *rollTime_ = nullptr, *rollAxis_ = nullptr;
    int heightSamples_ = 0, rollSamples_ = 0;
};

#include "mainwindow.h"
#include "flightmap.h"
#include "ui_mainwindow.h"
#include <QChart>
#include <QChartView>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QHeaderView>
#include <QLabel>
#include <QLineSeries>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QTabWidget>
#include <QValueAxis>
#include <QVBoxLayout>
#include <cmath>
namespace {
QChartView *makeChart(const QString &title, const QList<QLineSeries*> &series,
                      QValueAxis *&time, QValueAxis *&value, double low, double high) {
    auto *chart = new QChart;
    chart->setTitle(title);
    chart->legend()->setVisible(true);
    chart->legend()->setAlignment(Qt::AlignBottom);
    chart->setMargins(QMargins(3,3,3,3));
    time = new QValueAxis; value = new QValueAxis;
    time->setRange(0,30); time->setTitleText(QStringLiteral("Время, с"));
    value->setRange(low,high);
    chart->addAxis(time,Qt::AlignBottom); chart->addAxis(value,Qt::AlignLeft);
    for(auto *line:series) {
        chart->addSeries(line); line->attachAxis(time); line->attachAxis(value);
    }
    auto *view = new QChartView(chart);
    view->setRenderHint(QPainter::Antialiasing);
    view->setMinimumHeight(230);
    return view;
}
void append(QLineSeries *line, double time, double value) {
    line->append(time,value);
    if(line->count()>300) line->remove(0);
}
}
MainWindow::MainWindow(quint16 listenPort, QWidget *parent)
    : QMainWindow(parent), ui_(std::make_unique<Ui::MainWindow>()), listenPort_(listenPort) {
    ui_->setupUi(this); buildUi();
    setWindowTitle(QStringLiteral("Практика 5 — фильтрация и мониторинг парка — вариант 2"));
    resize(1180,880); setMinimumSize(980,780);
    auto &registry=telemetry_.fleet();
    connect(&registry,&FleetRegistry::vehicleUpdated,&hub_,&TelemetryHub::publish);
    connect(&registry,&FleetRegistry::vehicleUpdated,&logger_,&FlightLogger::onTelemetry);
    connect(&registry,&FleetRegistry::vehicleAppeared,&logger_,&FlightLogger::onAppeared);
    connect(&registry,&FleetRegistry::vehicleLost,&logger_,&FlightLogger::onLost);
    connect(&telemetry_,&TelemetryModel::flightModeChanged,&logger_,&FlightLogger::onMode);
    connect(&network_,&MavlinkManager::structuredEvent,&logger_,&FlightLogger::writeEvent);
    connect(&network_,&MavlinkManager::faultReceived,&logger_,&FlightLogger::onFault);
    connect(&logger_,&FlightLogger::recordAdded,this,&MainWindow::showLog);
    connect(&registry,&FleetRegistry::vehicleUpdated,map_,&FlightMap::updateVehicle);
    connect(&registry,&FleetRegistry::vehicleLost,map_,&FlightMap::vehicleLost);
    connect(&registry,&FleetRegistry::changed,this,&MainWindow::updateFleet);
    connect(&network_,&MavlinkManager::countersChanged,this,&MainWindow::updateStatus);
    connect(&network_,&MavlinkManager::portChanged,this,&MainWindow::updateStatus);
    connect(&network_,&MavlinkManager::aircraftSelected,this,&MainWindow::resetPlots);
    connect(&telemetry_,&TelemetryModel::linkChanged,this,&MainWindow::updateStatus);
    connect(&network_,&MavlinkManager::commandChanged,this,[this](const QString &message,const QString &) {
        command_->setText(message); updateStatus();
    });
    connect(&hub_,&TelemetryHub::errorOccurred,this,[this](const QString &reason) {
        logger_.writeEvent(0,"warning",reason); socketStatus_->setText(reason);
    });
    connect(&online_,&MapProvider::errorOccurred,this,[this](const QString &reason) {
        logger_.writeEvent(0,"warning",reason);
    });
    connect(&telemetry_,&TelemetryModel::filteredSample,this,
        [this](quint8 id,double raw,double exp,double kal,double rawRms,double expRms,double kalRms) {
            if(id != quint8(network_.selectedAircraft()>>8)) return;
            const double t=heightSamples_++*.1;
            append(raw_,t,raw); append(exponential_,t,exp); append(kalman_,t,kal);
            heightTime_->setRange(qMax(0.0,t-30),qMax(10.0,t));
            heightAxis_->setRange(qMin(-2.0,raw-5),qMax(45.0,raw+10));
            if (std::isfinite(rawRms))
                rms_->setText(QStringLiteral("СКО, м: сырая %1 | экспоненциальный %2 | Калман %3")
                    .arg(rawRms,0,'f',3).arg(expRms,0,'f',3).arg(kalRms,0,'f',3));
            else rms_->setText(QStringLiteral("СКО недоступно: источник не передаёт истинную высоту"));
        });
    connect(&telemetry_,&TelemetryModel::rollSample,this,[this](quint8 id,double gyro,double accel,double filtered) {
        if(id != quint8(network_.selectedAircraft()>>8)) return;
        const double t=rollSamples_++*.1;
        append(gyro_,t,gyro); append(accel_,t,accel); append(roll_,t,filtered);
        rollTime_->setRange(qMax(0.0,t-30),qMax(10.0,t));
        rollAxis_->setRange(qMin(-15.0,gyro-5),qMax(15.0,gyro+5));
    });
    connect(&telemetry_,&TelemetryModel::filterChanged,this,&MainWindow::updateFilterPlot);
    updateFilterPlot();
    if(hub_.start(8765)) socketStatus_->setText(QStringLiteral("WebSocket: ws://127.0.0.1:%1").arg(hub_.port()));
    updateStatus();
}
MainWindow::~MainWindow() = default;
bool MainWindow::openChannel() {
    if(!network_.start(listenPort_)) return false;
    listenPort_=network_.localPort();
    first_.setDestinationPort(listenPort_); second_.setDestinationPort(listenPort_);
    return true;
}
void MainWindow::startDemo() {
    if(!network_.isOpen() && !openChannel()) return;
    first_.start(listenPort_); second_.start(listenPort_);
}
void MainWindow::buildUi() {
    auto *root=ui_->dashboard;
    root->setContentsMargins(12,12,12,12); root->setSpacing(8);
    auto *link=new QHBoxLayout;
    channel_=new QPushButton(QStringLiteral("Открыть канал")); channel_->setObjectName("btnStartLink");
    auto *demo=new QPushButton(QStringLiteral("Запустить два эмулятора")); demo->setObjectName("btnStartDemo");
    link->addWidget(channel_);link->addWidget(demo);
    for(int id=1;id<=2;++id) {
        auto *button=new QPushButton(QStringLiteral("БПЛА %1: запуск").arg(id));
        button->setObjectName(QString("simulatorTransmission%1").arg(id)); link->addWidget(button);
        UavSimulator *sim=id==1 ? &first_ : &second_;
        connect(button,&QPushButton::clicked,this,[this,sim] {
            if(sim->running()) sim->stop();
            else if(network_.isOpen() || openChannel()) sim->start(listenPort_);
        });
        connect(sim,&UavSimulator::stateChanged,this,[button,sim,id] {
            button->setText(QStringLiteral("БПЛА %1: %2").arg(id).arg(sim->running()?QStringLiteral("стоп"):QStringLiteral("запуск")));
        });
    }
    status_=new QLabel(QStringLiteral("Связь отсутствует")); status_->setObjectName("labelLinkStatus");
    link->addWidget(status_,1);root->addLayout(link);
    metrics_=new QLabel;root->addWidget(metrics_);
    connect(channel_,&QPushButton::clicked,this,[this] {
        if(network_.isOpen()) network_.stop(); else openChannel();
    });
    connect(demo,&QPushButton::clicked,this,&MainWindow::startDemo);

    auto *controls=new QHBoxLayout;
    controls->addWidget(new QLabel(QStringLiteral("Фильтр высоты:")));
    filter_=new QComboBox;filter_->setObjectName("comboFilter");
    filter_->addItems({QStringLiteral("Без фильтра"),QStringLiteral("Экспоненциальный"),QStringLiteral("Калман")});
    filter_->setCurrentIndex(1);controls->addWidget(filter_);
    controls->addWidget(new QLabel(QStringLiteral("α:")));
    auto *alpha=new QDoubleSpinBox;alpha->setObjectName("spinAlpha");alpha->setRange(.05,1);alpha->setSingleStep(.05);alpha->setValue(.2);controls->addWidget(alpha);
    controls->addStretch();
    controls->addWidget(new QLabel(QStringLiteral("Высота взлёта, м:")));
    target_=new QDoubleSpinBox;target_->setObjectName("spinTakeoffAltitude");target_->setRange(10,500);target_->setValue(80);controls->addWidget(target_);
    takeoff_=new QPushButton(QStringLiteral("Взлёт"));takeoff_->setObjectName("btnTakeoff");controls->addWidget(takeoff_);
    land_=new QPushButton(QStringLiteral("Посадка"));land_->setObjectName("btnLand");controls->addWidget(land_);
    root->addLayout(controls);
    connect(filter_,&QComboBox::currentIndexChanged,this,[this](int index){telemetry_.setFilterType(TelemetryModel::FilterType(index));});
    connect(alpha,&QDoubleSpinBox::valueChanged,&telemetry_,&TelemetryModel::setAlpha);
    connect(takeoff_,&QPushButton::clicked,this,[this]{network_.sendTakeoff(target_->value());});
    connect(land_,&QPushButton::clicked,&network_,&MavlinkManager::sendLand);
    command_=new QLabel(QStringLiteral("Команд пока нет"));command_->setObjectName("labelCommandStatus");root->addWidget(command_);

    auto *tabs=new QTabWidget;tabs->setObjectName("telemetryTabs");
    raw_=new QLineSeries;raw_->setName(QStringLiteral("Высота сырая"));
    exponential_=new QLineSeries;exponential_->setName(QStringLiteral("Экспоненциальный"));
    kalman_=new QLineSeries;kalman_->setName(QStringLiteral("Калман"));
    auto *height=makeChart(QStringLiteral("Высота выбранного БПЛА, м"),{raw_,exponential_,kalman_},heightTime_,heightAxis_,-2,45);
    height->setObjectName("chartView");tabs->addTab(height,QStringLiteral("Высота"));
    gyro_=new QLineSeries;gyro_->setName(QStringLiteral("Гироскоп: интеграл с дрейфом"));
    accel_=new QLineSeries;accel_->setName(QStringLiteral("Акселерометр"));
    roll_=new QLineSeries;roll_->setName(QStringLiteral("Комплементарный, α=0.98"));
    tabs->addTab(makeChart(QStringLiteral("Крен выбранного БПЛА, °"),{gyro_,accel_,roll_},rollTime_,rollAxis_,-15,15),QStringLiteral("Крен — вариант 2"));
    auto *mapPage=new QWidget;auto *mapLayout=new QVBoxLayout(mapPage);
    auto *mapControls=new QHBoxLayout;
    auto *provider=new QComboBox;provider->addItems({offline_.name(),online_.name()});provider->setObjectName("comboMapProvider");mapControls->addWidget(provider);
    auto *plus=new QPushButton("+");auto *minus=new QPushButton("−");plus->setObjectName("btnZoomIn");minus->setObjectName("btnZoomOut");
    mapControls->addWidget(plus);mapControls->addWidget(minus);
    auto *zoom=new QLabel("Zoom: 15");mapControls->addWidget(zoom);
    mapControls->addStretch();mapControls->addWidget(new QLabel(QStringLiteral("© OpenStreetMap contributors")));
    mapLayout->addLayout(mapControls);map_=new FlightMap;map_->setProvider(&offline_);mapLayout->addWidget(map_,1);
    const QList<MapProvider*> providers{&offline_,&online_};
    connect(provider,&QComboBox::currentIndexChanged,this,[this,providers](int index){map_->setProvider(providers.at(index));});
    connect(plus,&QPushButton::clicked,this,[this,zoom]{map_->setZoom(map_->zoom()+1);zoom->setText(QString("Zoom: %1").arg(map_->zoom()));});
    connect(minus,&QPushButton::clicked,this,[this,zoom]{map_->setZoom(map_->zoom()-1);zoom->setText(QString("Zoom: %1").arg(map_->zoom()));});
    tabs->addTab(mapPage,QStringLiteral("Карта"));root->addWidget(tabs,1);
    rms_=new QLabel(QStringLiteral("СКО: нет данных"));rms_->setObjectName("labelRms");root->addWidget(rms_);

    fleet_=new QTableWidget(0,8);fleet_->setObjectName("aircraftTable");
    fleet_->setHorizontalHeaderLabels({"System ID",QStringLiteral("Последний пакет"),QStringLiteral("Широта"),QStringLiteral("Долгота"),QStringLiteral("Высота, м"),QStringLiteral("Статус"),QStringLiteral("Принято"),QStringLiteral("Потеряно")});
    fleet_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);fleet_->verticalHeader()->hide();
    fleet_->setEditTriggers(QAbstractItemView::NoEditTriggers);fleet_->setSelectionBehavior(QAbstractItemView::SelectRows);fleet_->setSelectionMode(QAbstractItemView::SingleSelection);fleet_->setMaximumHeight(135);
    root->addWidget(fleet_);
    connect(fleet_,&QTableWidget::currentCellChanged,this,[this](int row){
        if(auto *item=fleet_->item(row,0)) network_.selectAircraft(quint16((item->text().toUInt()<<8)|1));
    });
    auto *journalHead=new QHBoxLayout;journalHead->addWidget(new QLabel(QStringLiteral("Журнал событий")));journalHead->addStretch();
    auto *skip=new QPushButton(QStringLiteral("Пропустить 2 пакета БПЛА 2"));skip->setObjectName("btnSkipTwo");journalHead->addWidget(skip);
    connect(skip,&QPushButton::clicked,&second_,&UavSimulator::skipTwo);
    auto *corrupt=new QPushButton(QStringLiteral("Повредить пакет БПЛА 2"));journalHead->addWidget(corrupt);connect(corrupt,&QPushButton::clicked,&second_,&UavSimulator::corruptNext);
    auto *save=new QPushButton(QStringLiteral("Экспорт CSV"));save->setObjectName("btnExportCsv");journalHead->addWidget(save);root->addLayout(journalHead);
    journal_=new QListWidget;journal_->setObjectName("listCommandLog");journal_->setMaximumHeight(110);root->addWidget(journal_);
    connect(save,&QPushButton::clicked,this,[this]{
        const auto path=QFileDialog::getSaveFileName(this,QStringLiteral("Экспорт журнала"),"flight-log.csv","CSV (*.csv)");
        if(path.isEmpty())return;
        if(!logger_.saveToFile(path)) QMessageBox::warning(this,QStringLiteral("Экспорт"),QStringLiteral("Не удалось записать файл"));
        else logger_.writeEvent(0,"info",QStringLiteral("Журнал экспортирован: %1").arg(path));
    });
    socketStatus_=new QLabel;root->addWidget(socketStatus_);
}
void MainWindow::updateFleet() {
    const QSignalBlocker block(fleet_);
    auto &f=telemetry_.fleet();const auto ids=f.ids();fleet_->setRowCount(ids.size());
    for(int row=0;row<ids.size();++row) {
        const auto id=ids.at(row);
        const QStringList values{QString::number(id),f.lastPacket(id).toString("HH:mm:ss.zzz"),
            f.hasPosition(id)?QString::number(f.latitude(id),'f',7):"—",
            f.hasPosition(id)?QString::number(f.longitude(id),'f',7):"—",
            f.hasPosition(id)?QString::number(f.altitude(id),'f',2):"—",
            f.online(id)?"Online":"Offline",QString::number(f.received(id)),QString::number(f.lost(id))};
        for(int col=0;col<values.size();++col) {
            if(!fleet_->item(row,col))fleet_->setItem(row,col,new QTableWidgetItem);
            fleet_->item(row,col)->setText(values.at(col));
        }
        fleet_->item(row,5)->setForeground(f.online(id)?QColor("#08752c"):QColor(Qt::gray));
        if(id==quint8(network_.selectedAircraft()>>8) && fleet_->currentRow()!=row)fleet_->selectRow(row);
    }
    updateStatus();
}
void MainWindow::updateStatus() {
    status_->setText(telemetry_.connected()?QStringLiteral("Связь установлена"):QStringLiteral("Связь отсутствует"));
    status_->setStyleSheet(telemetry_.connected()?"color:green":"color:#b00020");
    channel_->setText(network_.isOpen()?QStringLiteral("Закрыть канал"):QStringLiteral("Открыть канал"));
    takeoff_->setEnabled(telemetry_.connected()&&!network_.waiting());land_->setEnabled(takeoff_->isEnabled());
    const auto selected=network_.selectedAircraft()>>8;
    metrics_->setText(QStringLiteral("UDP 127.0.0.1:%1 | Принято: %2 | Потеряно: %3 | Ошибок: %4 | %5 пак./с | Выбран БПЛА: %6")
        .arg(network_.isOpen()?network_.localPort():listenPort_).arg(network_.received()).arg(network_.lost()).arg(network_.errors()).arg(network_.packetsPerSecond()).arg(selected));
}
void MainWindow::resetPlots() {
    for(auto *line:{raw_,exponential_,kalman_,gyro_,accel_,roll_})line->clear();
    heightSamples_=rollSamples_=0;
    heightTime_->setRange(0,30);rollTime_->setRange(0,30);
    rms_->setText(QStringLiteral("СКО: ожидание данных выбранного БПЛА"));
}
void MainWindow::showLog(const LogRecord &record) {
    auto *item=new QListWidgetItem(QStringLiteral("%1 | %2 | sysid=%3 | %4")
        .arg(record.timestamp.toString("HH:mm:ss.zzz"),record.severity).arg(record.sysid).arg(record.message));
    if(record.severity=="critical")item->setForeground(QColor("#b00020"));
    else if(record.severity=="warning")item->setForeground(QColor("#975400"));
    item->setToolTip(item->text());journal_->addItem(item);journal_->scrollToBottom();
    while(journal_->count()>200)delete journal_->takeItem(0);
}

void MainWindow::updateFilterPlot() {
    const auto type=telemetry_.filterType();
    raw_->setVisible(true);
    exponential_->setVisible(type!=TelemetryModel::NoFilter);
    kalman_->setVisible(type!=TelemetryModel::NoFilter);
    const QList<QLineSeries*> lines{raw_,exponential_,kalman_};
    for(int index=0;index<lines.size();++index) {
        auto pen=lines.at(index)->pen();
        pen.setWidthF(index==int(type)?3.0:1.3);
        lines.at(index)->setPen(pen);
    }
}

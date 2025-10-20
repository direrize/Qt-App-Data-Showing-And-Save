#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QSerialPort>
#include <QTableWidget>
#include <QPushButton>
#include <QTimer>
#include <QDateTime>
#include <QStackedWidget>
#include <QtCharts/QChartView>
#include <QtCharts/QLineSeries>
#include <QtCharts/QValueAxis>
#include <QtCharts/QDateTimeAxis>
#include <QFile>
#include <QTextStream>

QT_CHARTS_USE_NAMESPACE

    class SerialMonitor : public QMainWindow
{
    Q_OBJECT

public:
    explicit SerialMonitor(QWidget *parent = nullptr);
    ~SerialMonitor();

private slots:
    void readData();
    void toggleConnection();
    void processBuffer();
    void toggleView();
    void toggleRecording();

private:
    void setupUI();
    void setupSerialPort();
    void setupChart();
    void parseAndDisplayData(const QString& line, const QDateTime& timestamp);
    QByteArray removeSpecialChars(const QByteArray &data);
    double convertScientificToDouble(const QString& sciValue);
    void updateChart(double value, const QDateTime& timestamp);
    void startRecording();
    void stopRecording();
    void processLine(const QByteArray &lineData);
    //void processLine(const QByteArray &lineData, const QDateTime &timestamp);
    //void handleParsed(const QString &sensor, const QString &unit, const QString &valueStr, const QDateTime &timestamp);

    QSerialPort *serial;
    QTableWidget *dataTable;
    QPushButton *connectButton;
    QPushButton *viewToggleButton;
    QPushButton *recordButton;
    QStackedWidget *stackedWidget;

    // Графические компоненты
    QChart *chart;
    QChartView *chartView;
    QLineSeries *series;
    QDateTimeAxis *axisX;
    QValueAxis *axisY;

    QByteArray readBuffer;
    QTimer *bufferTimer;
    static const int maxBufferSize = 2048;

    bool filterControlChars = true;
    QDateTime lastUpdateTime;

    // Для записи в файл
    bool isRecording = false;
    QFile *logFile = nullptr;
    QTextStream *logStream = nullptr;

    //QString lastHeader;
};

#endif // MAINWINDOW_H

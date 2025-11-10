#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QSerialPort>
#include <QPushButton>
#include <QTimer>
#include <QDateTime>
#include <QtCharts/QChartView>
#include <QtCharts/QLineSeries>
#include <QtCharts/QValueAxis>
#include <QtCharts/QDateTimeAxis>
#include <QtCharts/QLogValueAxis>
#include <QFile>
#include <QTextStream>
#include <QLabel>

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
    void toggleRecording();

private:
    void setupUI();
    void setupSerialPort();
    void setupChart();
    void parseAndDisplayData(const QString& line, const QDateTime& timestamp);
    QByteArray removeSpecialChars(const QByteArray &data);
    double convertScientificToDouble(const QString& sciValue);
    void updateChart(double value, const QDateTime& timestamp, const QString& sensor);
    void startRecording();
    void stopRecording();
    void processLine(const QByteArray &lineData, const QDateTime& timestamp);
    QString formatScientificFromString(const QString& sciValue);
    QString formatExponentFromString(const QString& exponentStr);
    void updateTimeWindow(const QDateTime& currentTime);

    QSerialPort *serial;
    QPushButton *connectButton;
    QPushButton *recordButton;

    // Графические компоненты
    QChart *chart;
    QChartView *chartView;
    QLineSeries *seriesTM2;  // Для датчика TM2 (Пирани)
    QLineSeries *seriesPM1;  // Для датчика PM1 (Пеннинг)
    QDateTimeAxis *axisX;
    QLogValueAxis *axisY;

    // Метки для отображения текущих значений
    QLabel *pressure1Label;
    QLabel *pressure2Label;
    QLabel *pressure1Value;
    QLabel *pressure2Value;

    QByteArray readBuffer;
    QTimer *bufferTimer;
    static const int maxBufferSize = 2048;

    // Для записи в файл
    bool isRecording = false;
    QFile *logFile = nullptr;
    QTextStream *logStream = nullptr;
    QTextCodec *textCodec = nullptr;

    // Хранение последних значений давления
    double lastPressure1 = 0.0;
    double lastPressure2 = 0.0;
    QString pressure1Unit = "";
    QString pressure2Unit = "";

    // Для хранения данных графика
    QVector<QPointF> pointsTM2;
    QVector<QPointF> pointsPM1;
    static const int displayMinutes = 10; // Отображать последние 10 минут

    QDateTime displayStartTime;
    bool isDisplayStartSet = false;
};

#endif // MAINWINDOW_H

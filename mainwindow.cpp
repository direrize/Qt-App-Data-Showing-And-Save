#include "mainwindow.h"
#include <QVBoxLayout>
#include <QMessageBox>
#include <QStatusBar>
#include <QSerialPortInfo>
#include <QDebug>
#include <QRegularExpression>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QFileDialog>
#include <QDir>
#include <QLocale>

SerialMonitor::SerialMonitor(QWidget *parent)
    : QMainWindow(parent), serial(nullptr)
{
    setupChart();
    setupUI();
    setupSerialPort();

    bufferTimer = new QTimer(this);
    bufferTimer->setInterval(100);
    bufferTimer->setSingleShot(true);
    connect(bufferTimer, &QTimer::timeout, this, &SerialMonitor::processBuffer);

    readBuffer.reserve(maxBufferSize);
}

SerialMonitor::~SerialMonitor()
{
    if (serial && serial->isOpen()) {
        serial->close();
    }
    stopRecording();
}

void SerialMonitor::setupUI()
{
    // Центральный виджет
    QWidget *centralWidget = new QWidget(this);
    QVBoxLayout *mainLayout = new QVBoxLayout(centralWidget);

    // Группа для отображения текущих значений давления
    QGroupBox *pressureGroup = new QGroupBox("Текущие значения давления");
    QHBoxLayout *pressureLayout = new QHBoxLayout(pressureGroup);

    // Первое давление
    QWidget *pressure1Widget = new QWidget();
    QVBoxLayout *pressure1Layout = new QVBoxLayout(pressure1Widget);
    pressure1Label = new QLabel("Датчик Пирани");
    pressure1Value = new QLabel("--");

    // Второе давление
    QWidget *pressure2Widget = new QWidget();
    QVBoxLayout *pressure2Layout = new QVBoxLayout(pressure2Widget);
    pressure2Label = new QLabel("Датчик Пеннинга");
    pressure2Value = new QLabel("--");

    // Увеличиваем шрифт для лучшей читаемости
    QFont valueFont = pressure1Value->font();
    valueFont.setPointSize(16);
    valueFont.setBold(true);
    pressure1Value->setFont(valueFont);
    pressure2Value->setFont(valueFont);

    QFont labelFont = pressure1Label->font();
    labelFont.setPointSize(12);
    pressure1Label->setFont(labelFont);
    pressure2Label->setFont(labelFont);

    pressure1Layout->addWidget(pressure1Label);
    pressure1Layout->addWidget(pressure1Value);
    pressure2Layout->addWidget(pressure2Label);
    pressure2Layout->addWidget(pressure2Value);

    pressureLayout->addWidget(pressure1Widget);
    pressureLayout->addWidget(pressure2Widget);
    pressureLayout->addStretch();

    // Кнопки управления
    QHBoxLayout *buttonLayout = new QHBoxLayout();
    connectButton = new QPushButton("Подключить");
    recordButton = new QPushButton("Начать запись");

    buttonLayout->addWidget(connectButton);
    buttonLayout->addWidget(recordButton);
    buttonLayout->addStretch();

    // Компоновка
    mainLayout->addWidget(pressureGroup);
    mainLayout->addWidget(chartView);  // График
    mainLayout->addLayout(buttonLayout);

    // Настройка главного окна
    setCentralWidget(centralWidget);
    resize(1000, 600);
    setWindowTitle("Монитор давления");
    statusBar()->showMessage("Готово к подключению");

    // Соединение сигналов
    connect(connectButton, &QPushButton::clicked, this, &SerialMonitor::toggleConnection);
    connect(recordButton, &QPushButton::clicked, this, &SerialMonitor::toggleRecording);
}

void SerialMonitor::setupChart()
{
    // Создаем график
    chart = new QChart();
    chart->setTitle("Динамика давления");
    chart->setTheme(QChart::ChartThemeLight);
    chart->setBackgroundBrush(Qt::white);

    // Создаем серию данных
    series = new QLineSeries();
    series->setName("Давление");

    // Настраиваем внешний вид линии
    QPen pen(Qt::blue);
    pen.setWidth(2);
    series->setPen(pen);

    // Добавляем серию в график
    chart->addSeries(series);

    // Настройка осей
    axisX = new QDateTimeAxis();
    axisX->setTitleText("Время");
    axisX->setFormat("hh:mm:ss");
    axisX->setLabelsAngle(-45);
    chart->addAxis(axisX, Qt::AlignBottom);
    series->attachAxis(axisX);

    axisY = new QValueAxis();
    axisY->setTitleText("Значение");
    axisY->setLabelFormat("%.2f");
    chart->addAxis(axisY, Qt::AlignLeft);
    series->attachAxis(axisY);

    // Создаем виджет для отображения графика
    chartView = new QChartView(chart);
    chartView->setRenderHint(QPainter::Antialiasing);
}

void SerialMonitor::setupSerialPort()
{
    serial = new QSerialPort(this);

    // Поиск доступных портов
    const auto ports = QSerialPortInfo::availablePorts();
    if (!ports.isEmpty()) {
        bool com3Found = false;
        foreach (const QSerialPortInfo &port, ports) {
            if (port.portName() == "COM3") {
                serial->setPortName("COM3");
                com3Found = true;
                break;
            }
        }

        if (!com3Found) {
            serial->setPortName(ports.first().portName());
        }
    } else {
        statusBar()->showMessage("Нет доступных COM-портов!");
        return;
    }

    serial->setBaudRate(QSerialPort::Baud115200);
    serial->setDataBits(QSerialPort::Data8);
    serial->setParity(QSerialPort::NoParity);
    serial->setStopBits(QSerialPort::OneStop);
    serial->setFlowControl(QSerialPort::NoFlowControl);

    // Обработка ошибок порта
    connect(serial, &QSerialPort::errorOccurred, this, [this](QSerialPort::SerialPortError error) {
        if (error != QSerialPort::NoError) {
            QMessageBox::critical(this, "Ошибка порта", serial->errorString());
            toggleConnection();
        }
    });
}

double SerialMonitor::convertScientificToDouble(const QString& sciValue)
{
    QString value = sciValue.trimmed();
    value.replace(',', '.');
    value.remove(' ');

    QLocale locale(QLocale::C);
    bool ok;
    double result = locale.toDouble(value, &ok);

    if (!ok) {
        qWarning() << "Ошибка преобразования числа:" << sciValue;
        return 0.0;
    }
    return result;
}

void SerialMonitor::updateChart(double value, const QDateTime& timestamp)
{
    // Добавляем новую точку данных
    qint64 msecs = timestamp.toMSecsSinceEpoch();
    series->append(msecs, value);

    // Если это первая точка данных
    if (series->points().size() == 1) {
        axisY->setRange(value * 0.9, value * 1.1);
        axisX->setRange(
            timestamp.addSecs(-5),
            timestamp.addSecs(5)
            );
        return;
    }

    // Автоматическое масштабирование по X
    qreal minX = series->points().first().x();
    qreal maxX = series->points().last().x();
    axisX->setRange(
        QDateTime::fromMSecsSinceEpoch(minX),
        QDateTime::fromMSecsSinceEpoch(maxX)
        );

    // Находим min/max значений для оси Y
    qreal minY = series->points().first().y();
    qreal maxY = series->points().first().y();
    for (const QPointF &point : series->points()) {
        if (point.y() < minY) minY = point.y();
        if (point.y() > maxY) maxY = point.y();
    }

    // Добавляем 10% запаса по вертикали
    double range = maxY - minY;
    if (range < 0.1) {
        minY = minY - 0.1;
        maxY = maxY + 0.1;
    } else {
        minY = minY - range * 0.1;
        maxY = maxY + range * 0.1;
    }

    axisY->setRange(minY, maxY);
}

QByteArray SerialMonitor::removeSpecialChars(const QByteArray &data)
{
    QByteArray result;
    result.reserve(data.size());

    for (char c : data) {
        unsigned char uc = static_cast<unsigned char>(c);

        if (uc >= 32 && uc < 127) {
            result.append(c);
        }
        else if (uc == '\t' || uc == '\n' || uc == '\r') {
            result.append(c);
        }
    }

    return result;
}

void SerialMonitor::parseAndDisplayData(const QString& line, const QDateTime& timestamp)
{
    static QRegularExpression regex(
        R"((\w+):(\w+)\s*:\s*([-+]?[\d.]+(?:[Ee][-+]?\d+)?|OFF))"
        );

    QRegularExpressionMatch match = regex.match(line);
    if (match.hasMatch()) {
        QString sensor = match.captured(1);
        QString unit = match.captured(2);
        QString valueStr = match.captured(3);

        // Пропускаем данные если датчик выключен
        if (valueStr.compare("OFF", Qt::CaseInsensitive) == 0) {
            qDebug() << "Skipping OFF sensor:" << sensor;
            return;
        }

        double value = convertScientificToDouble(valueStr);

        // Обновляем соответствующий датчик
        if (sensor.contains("TM2")) {
            lastPressure1 = value;
            pressure1Unit = unit;
            pressure1Value->setText(QString("%1 %2").arg(value, 0, 'f', 4).arg(unit));
        }
        else if (sensor.contains("PM1")) {
            lastPressure2 = value;
            pressure2Unit = unit;
            pressure2Value->setText(QString("%1 %2").arg(value, 0, 'f', 4).arg(unit));
        }

        // Обновляем график
        updateChart(value, timestamp);

        // Запись в файл (если запись активна)
        if (isRecording && logFile && logFile->isOpen()) {
            *logStream << timestamp.toString("hh:mm:ss.zzz") << ","
                       << sensor << ","
                       << unit << ","
                       << valueStr << "\n";
            logStream->flush();
        }
    } else {
        qDebug() << "No match for line:" << line;
    }
}

void SerialMonitor::readData()
{
    QByteArray newData = serial->readAll();
    qDebug() << "Received data:" << newData;
    readBuffer.append(newData);

    if (readBuffer.size() > maxBufferSize) {
        readBuffer = readBuffer.right(maxBufferSize / 2);
    }

    bufferTimer->start();
}

void SerialMonitor::processBuffer()
{
    if (readBuffer.isEmpty()) return;

    readBuffer.replace("\r\n", "\n");
    readBuffer.replace('\r', '\n');

    int endIndex;
    while ((endIndex = readBuffer.indexOf('\n')) != -1) {
        QByteArray lineData = readBuffer.left(endIndex).trimmed();
        readBuffer = readBuffer.mid(endIndex + 1);

        if (!lineData.isEmpty()) {
            processLine(lineData);
        }
    }

    if (readBuffer.size() > maxBufferSize) {
        readBuffer = readBuffer.right(maxBufferSize / 2);
    }
}

void SerialMonitor::processLine(const QByteArray &lineData)
{
    QByteArray cleaned = removeSpecialChars(lineData);
    QString line = QString::fromLatin1(cleaned);
    line.remove('\r');

    if (!line.isEmpty()) {
        QDateTime timestamp = QDateTime::currentDateTime();
        parseAndDisplayData(line, timestamp);
    }
}

void SerialMonitor::toggleConnection()
{
    if (serial->isOpen()) {
        disconnect(serial, &QSerialPort::readyRead, this, &SerialMonitor::readData);
        serial->close();
        bufferTimer->stop();
        readBuffer.clear();
        connectButton->setText("Подключить");
        statusBar()->showMessage("Порт отключен");

        // Сбрасываем отображаемые значения
        pressure1Value->setText("--");
        pressure2Value->setText("--");
        series->clear();
    } else {
        if (serial->open(QIODevice::ReadOnly)) {
            readBuffer.clear();
            connect(serial, &QSerialPort::readyRead, this, &SerialMonitor::readData, Qt::UniqueConnection);
            connectButton->setText("Отключить");
            statusBar()->showMessage("Подключено к " + serial->portName() +
                                     " | " + QString::number(serial->baudRate()) + " бод");
            series->clear();
        } else {
            QMessageBox::critical(this, "Ошибка подключения",
                                  "Не удалось открыть порт:\n" + serial->errorString());
        }
    }
}

void SerialMonitor::toggleRecording()
{
    if (isRecording) {
        stopRecording();
    } else {
        startRecording();
    }
}

void SerialMonitor::startRecording()
{
    QString fileName = QFileDialog::getSaveFileName(
        this,
        "Выберите файл для записи",
        QDir::homePath(),
        "Текстовые файлы (*.txt);;Все файлы (*)"
        );

    if (fileName.isEmpty()) {
        return;
    }

    logFile = new QFile(fileName);
    if (!logFile->open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::critical(this, "Ошибка", "Не удалось открыть файл для записи");
        delete logFile;
        logFile = nullptr;
        return;
    }

    logStream = new QTextStream(logFile);
    *logStream << "Время,Датчик,Размерность,Значение\n";

    isRecording = true;
    recordButton->setText("Остановить запись");
    statusBar()->showMessage("Запись в файл: " + fileName);
}

void SerialMonitor::stopRecording()
{
    if (!isRecording) return;

    if (logStream) {
        delete logStream;
        logStream = nullptr;
    }

    if (logFile) {
        logFile->close();
        delete logFile;
        logFile = nullptr;
    }

    isRecording = false;
    recordButton->setText("Начать запись");
    statusBar()->showMessage("Запись остановлена");
}

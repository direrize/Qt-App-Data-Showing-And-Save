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
#include <QTextCodec>
#include <QLogValueAxis>

SerialMonitor::SerialMonitor(QWidget *parent)
    : QMainWindow(parent), serial(nullptr),  isDisplayStartSet(false)
{
    setupChart();
    setupUI();
    setupSerialPort();

    textCodec = QTextCodec::codecForName("Windows-1251");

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
    chart->legend()->setVisible(true);
    chart->legend()->setAlignment(Qt::AlignBottom);

    // Создаем серии данных для двух датчиков
    seriesTM2 = new QLineSeries();
    seriesTM2->setName("Датчик Пирани");

    seriesPM1 = new QLineSeries();
    seriesPM1->setName("Датчик Пеннинга");

    // Настраиваем внешний вид линий
    QPen penTM2(Qt::blue);
    penTM2.setWidth(2);
    seriesTM2->setPen(penTM2);

    QPen penPM1(Qt::red);
    penPM1.setWidth(2);
    seriesPM1->setPen(penPM1);

    // Добавляем серию в график
    chart->addSeries(seriesTM2);
    chart->addSeries(seriesPM1);

    // Настройка осей
    axisX = new QDateTimeAxis();
    axisX->setTitleText("Время");
    axisX->setFormat("hh:mm:ss");
    axisX->setLabelsAngle(-45);
    chart->addAxis(axisX, Qt::AlignBottom);
    seriesTM2->attachAxis(axisX);
    seriesPM1->attachAxis(axisX);

    axisY = new QLogValueAxis();
    axisY->setTitleText("Давление");
    axisY->setLabelFormat("%.1e");
    axisY->setBase(10.0);
    axisY->setMin(1e-7);
    axisY->setMax(1e4);
    chart->addAxis(axisY, Qt::AlignLeft);
    seriesTM2->attachAxis(axisY);
    seriesPM1->attachAxis(axisY);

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

    QLocale locale(QLocale::C);
    bool ok;
    double result = locale.toDouble(value, &ok);

    if (!ok) {
        qWarning() << "Ошибка преобразования числа:" << sciValue;
        return 0.0;
    }
    return result;
}

void SerialMonitor::updateTimeWindow(const QDateTime& currentTime)
{
    if (!isDisplayStartSet) {
        // Устанавливаем начальное время отображения
        displayStartTime = currentTime;
        isDisplayStartSet = true;

        // Устанавливаем фиксированное окно в 10 минут
        axisX->setRange(
            displayStartTime,
            displayStartTime.addSecs(displayMinutes * 60)
            );
    } else {
        // Проверяем, не вышло ли текущее время за пределы окна
        if (currentTime > displayStartTime.addSecs(displayMinutes * 60)) {
            // Сдвигаем окно вперед
            displayStartTime = currentTime.addSecs(-displayMinutes * 60);

            // Обновляем диапазон оси X
            axisX->setRange(
                displayStartTime,
                displayStartTime.addSecs(displayMinutes * 60)
                );

            // Удаляем точки, которые вышли за левую границу
            auto removeOldPoints = [this](QVector<QPointF>& points) {
                qint64 minTime = displayStartTime.toMSecsSinceEpoch();
                auto it = points.begin();
                while (it != points.end()) {
                    if (it->x() < minTime) {
                        it = points.erase(it);
                    } else {
                        ++it;
                    }
                }
            };

            removeOldPoints(pointsTM2);
            removeOldPoints(pointsPM1);
        }
    }
}

void SerialMonitor::updateChart(double value, const QDateTime& timestamp, const QString& sensor)
{
    qint64 msecs = timestamp.toMSecsSinceEpoch();

    // Обновляем временное окно
    updateTimeWindow(timestamp);

    // Добавляем точку в соответствующий вектор
    if (sensor.contains("TM2")) {
        pointsTM2.append(QPointF(msecs, value));
    } else if (sensor.contains("PM1")) {
        pointsPM1.append(QPointF(msecs, value));
    }

    // Обновляем серии на графике
    seriesTM2->replace(pointsTM2);
    seriesPM1->replace(pointsPM1);

    // Автоматическое масштабирование по Y
    if (!pointsTM2.isEmpty() || !pointsPM1.isEmpty()) {
        double minY = 1e10;
        double maxY = -1e10;

        // Находим min/max значений для обеих серий
        for (const QPointF &point : pointsTM2) {
            if (point.y() < minY) minY = point.y();
            if (point.y() > maxY) maxY = point.y();
        }
        for (const QPointF &point : pointsPM1) {
            if (point.y() < minY) minY = point.y();
            if (point.y() > maxY) maxY = point.y();
        }

        // Добавляем запас по вертикали в логарифмической шкале
        if (minY > 0 && maxY > 0) {
            minY = std::max(1e-10, minY * 0.1);
            maxY = maxY * 10.0;
            axisY->setMin(minY);
            axisY->setMax(maxY);
        }
    }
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
            if (sensor.contains("PM1")) {
                pressure2Value->setText("OFF");
            }
            else {
                pressure1Value->setText("OFF");
            }
            return;
        }

        double numericValue = convertScientificToDouble(valueStr);
        QString displayValue = formatScientificFromString(valueStr);

        // Обновляем соответствующий датчик
        if (sensor.contains("TM2")) {
            lastPressure1 = numericValue;
            pressure1Unit = unit;
            pressure1Value->setText(displayValue + " " + unit);
        }
        else if (sensor.contains("PM1")) {
            lastPressure2 = numericValue;
            pressure2Unit = unit;
            pressure2Value->setText(displayValue + " " + unit);
        }

        // Обновляем график
        updateChart(numericValue, timestamp, sensor);

        // Запись в файл (если запись активна)
        if (isRecording && logFile && logFile->isOpen()) {
            QTextCodec *codec = QTextCodec::codecForName("Windows-1251");
            QByteArray dataLine = codec->fromUnicode(
                timestamp.toString("hh:mm:ss.zzz") + "," +
                sensor + "," +
                unit + "," +
                valueStr + "\n"
                );
            logFile->write(dataLine);
            logFile->flush();
        }
    } else {
        qDebug() << "No match for line:" << line;
    }
}

void SerialMonitor::readData()
{
    QByteArray newData = serial->readAll();
    qDebug() << "Received data:" << newData;
    QDateTime timestamp = QDateTime::currentDateTime();

    readBuffer.append(newData);

    if (!bufferTimer->isActive()) {
        bufferTimer->start();
    }

    if (readBuffer.size() > maxBufferSize) {
        readBuffer = readBuffer.right(maxBufferSize / 2);
    }
}

void SerialMonitor::processBuffer()
{
    if (readBuffer.isEmpty()) return;

    QDateTime timestamp = QDateTime::currentDateTime();

    // Быстрая очистка и разбор данных за один проход
    int start = 0;
    int end = 0;

    for (int i = 0; i < readBuffer.size(); ++i) {
        char c = readBuffer[i];

        if (c == '\n' || c == '\r') {
            if (end > start) {
                // Извлекаем и обрабатываем строку
                QByteArray lineData = readBuffer.mid(start, end - start);
                processLine(lineData, timestamp);
            }
            start = i + 1;
            end = i + 1;
        } else if (c >= 32 && c < 127) { // Только печатные символы
            end = i + 1;
        }
        // Игнорируем остальные символы
    }

    // Обновляем буфер - оставляем только необработанную часть
    if (start > 0) {
        readBuffer = readBuffer.mid(start);
    }
}

void SerialMonitor::processLine(const QByteArray &lineData, const QDateTime& timestamp)
{
    if (lineData.isEmpty()) return;

    QString line = QString::fromLatin1(lineData);
    parseAndDisplayData(line, timestamp);
}

QString SerialMonitor::formatScientificFromString(const QString& sciValue)
{
    QString value = sciValue.trimmed().toUpper();

    // Парсим мантиссу и экспоненту напрямую из строки
    QStringList parts = value.split('E', Qt::SkipEmptyParts);
    if (parts.size() != 2) {
        return value; // Если не экспоненциальная запись, возвращаем как есть
    }

    QString mantissa = parts[0].trimmed();
    QString exponentStr = parts[1].trimmed();

    QString cleanExp = exponentStr;
    if (cleanExp.startsWith('+')) {
        cleanExp = cleanExp.mid(1);
    }
    if (cleanExp.startsWith('0') && cleanExp.length() > 1) {
        cleanExp = cleanExp.mid(1);
    }

    return mantissa + "e" + cleanExp;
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
        pointsTM2.clear();
        pointsPM1.clear();
        seriesTM2->clear();
        seriesPM1->clear();
        isDisplayStartSet = false;
    } else {
        if (serial->open(QIODevice::ReadOnly)) {
            readBuffer.clear();
            connect(serial, &QSerialPort::readyRead, this, &SerialMonitor::readData, Qt::UniqueConnection);
            connectButton->setText("Отключить");
            statusBar()->showMessage("Подключено к " + serial->portName() +
                                     " | " + QString::number(serial->baudRate()) + " бод");
            pointsTM2.clear();
            pointsPM1.clear();
            seriesTM2->clear();
            seriesPM1->clear();
            isDisplayStartSet = false;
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

    QByteArray header = textCodec->fromUnicode("Время,Датчик,Размерность,Значение\n");
    logFile->write(header);
    logFile->flush();

    isRecording = true;
    recordButton->setText("Остановить запись");
    statusBar()->showMessage("Запись в файл: " + fileName);
}

void SerialMonitor::stopRecording()
{
    if (!isRecording) return;

    if (logFile) {
        logFile->close();
        delete logFile;
        logFile = nullptr;
    }

    isRecording = false;
    recordButton->setText("Начать запись");
    statusBar()->showMessage("Запись остановлена");
}

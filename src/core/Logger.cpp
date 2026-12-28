#include "core/Logger.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMutex>
#include <QMutexLocker>
#include <QTextStream>
#include <cstdio>

namespace opendeck::core {

namespace {

constexpr qint64 kMaxLogBytes = 2 * 1024 * 1024;
QMutex g_logMutex;
QString g_logFilePath;

const char* levelName(QtMsgType type) {
    switch (type) {
    case QtDebugMsg: return "DEBUG";
    case QtInfoMsg: return "INFO";
    case QtWarningMsg: return "WARN";
    case QtCriticalMsg: return "CRIT";
    case QtFatalMsg: return "FATAL";
    }
    return "LOG";
}

void rotateIfNeeded() {
    QFile info(g_logFilePath);
    if (!info.exists() || info.size() < kMaxLogBytes) {
        return;
    }
    const QString backup = g_logFilePath + QStringLiteral(".1");
    QFile::remove(backup);
    QFile::rename(g_logFilePath, backup);
}

void messageHandler(QtMsgType type, const QMessageLogContext& context, const QString& msg) {
    const QString line = QStringLiteral("[%1] [%2] %3\n")
                                 .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz")),
                                      QLatin1String(levelName(type)),
                                      msg);
    QMutexLocker locker(&g_logMutex);
    if (!g_logFilePath.isEmpty()) {
        rotateIfNeeded();
        QFile file(g_logFilePath);
        if (file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
            QTextStream stream(&file);
            stream << line;
        }
    }
    if (type != QtDebugMsg || qEnvironmentVariableIsSet("ODE_VERBOSE")) {
        const QByteArray utf8 = line.toUtf8();
        std::fwrite(utf8.constData(), 1, static_cast<size_t>(utf8.size()), stderr);
        std::fflush(stderr);
    }
    Q_UNUSED(context);
}

} // namespace

void installLogger(const QString& logDirectory) {
    QDir().mkpath(logDirectory);
    {
        QMutexLocker locker(&g_logMutex);
        g_logFilePath = logDirectory + QStringLiteral("/open-deck-export.log");
    }
    qInstallMessageHandler(messageHandler);
}

} // namespace opendeck::core

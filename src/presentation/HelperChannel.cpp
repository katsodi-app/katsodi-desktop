#include "presentation/HelperChannel.h"

namespace katsodi {

ProcessChannel::ProcessChannel(QString program, QObject *parent) : HelperChannel(parent)
{
    m_process.setProgram(std::move(program));
    m_process.setProcessChannelMode(QProcess::SeparateChannels);
    m_process.setStandardErrorFile(QProcess::nullDevice());
    connect(&m_process, &QProcess::readyReadStandardOutput, this,
            [this] { emit output(m_process.readAllStandardOutput()); });
    connect(&m_process, &QProcess::finished, this, [this](int, QProcess::ExitStatus) { emit finished(); });
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            emit failedToStart();
    });
}

void ProcessChannel::start(const QStringList &arguments, const QProcessEnvironment &environment)
{
    m_process.setArguments(arguments);
    m_process.setProcessEnvironment(environment);
    m_process.start();
}

void ProcessChannel::write(const QByteArray &line)
{
    // QProcess keeps what is written while it starts.
    if (m_process.state() != QProcess::NotRunning)
        m_process.write(line);
}

void ProcessChannel::stopNow()
{
    disconnect(&m_process, nullptr, this, nullptr);
    m_process.closeWriteChannel();
    if (!m_process.waitForFinished(2000))
        m_process.kill();
    m_process.waitForFinished(1000);
}

} // namespace katsodi

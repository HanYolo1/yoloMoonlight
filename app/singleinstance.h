#pragma once

#include <QObject>
#include <QString>

class QLocalServer;

// Keeps a second copy of the GUI from starting while one is already running.
// Two copies can each start a stream to the same host; on a 1 Gbps client the
// second stream starves the first and the host's audio flips between them.
// The second copy asks the first to come to the front and then exits.
class SingleInstanceGuard : public QObject
{
    Q_OBJECT

public:
    explicit SingleInstanceGuard(QObject* parent = nullptr);

    // True if another copy answered; the caller should exit. Otherwise this
    // copy becomes the one that later copies talk to.
    bool notifyRunningInstance();

signals:
    void activationRequested();

private:
    static QString serverName();

    QLocalServer* m_Server = nullptr;
};

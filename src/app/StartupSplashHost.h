#pragma once
#include "StartupSplash.h"
#include <QApplication>
#include <QLocalServer>
#include <QLocalSocket>
#include <QPointer>
#include <QProcess>
#include <QUuid>
#include <functional>

namespace UI {
// The splash has its own GUI event loop while Qt constructs the workspace.
inline int runStartupSplash(QApplication& app,const QString& channel) {
    StartupSplash splash;
    QLocalSocket socket;
    QByteArray command;
    bool ready=false;
    QObject::connect(&socket,&QLocalSocket::readyRead,&app,[&] {
        command+=socket.readAll();
        if(command.contains("cancel")){app.quit();return;}
        if(!ready && command.contains("ready")) {
            ready=true;splash.markReady();
            QTimer::singleShot(splash.remainingMinimumTime(),&app,[&app]{app.quit();});
        }
    });
    QObject::connect(&socket,&QLocalSocket::disconnected,&app,[&]{if(!ready)app.quit();});
    QObject::connect(&socket,&QLocalSocket::errorOccurred,&app,[&](auto){app.quit();});
    socket.connectToServer(channel);
    splash.show();
    return app.exec();
}

class StartupSplashHost final:public QObject {
public:
    void start(std::function<void()> done) {
        m_done=std::move(done);
        const auto channel="PromptModifier2-splash-"+QUuid::createUuid().toString(QUuid::WithoutBraces);
        m_server.setSocketOptions(QLocalServer::UserAccessOption);
        if(!m_server.listen(channel)){m_closed=true;return;}
        connect(&m_server,&QLocalServer::newConnection,this,[this] {
            m_socket=m_server.nextPendingConnection();
            if(m_ready)sendReady();
        });
        connect(&m_process,&QProcess::finished,this,[this](int,QProcess::ExitStatus){m_closed=true;deliver();});
        connect(&m_process,&QProcess::errorOccurred,this,[this](auto error) {
            if(error==QProcess::FailedToStart){m_closed=true;deliver();}
        });
        m_process.start(QCoreApplication::applicationFilePath(),{"--startup-splash-helper",channel});
    }
    void markReady(){m_ready=true;if(m_closed)deliver();else sendReady();}
    void cancel(){m_cancelled=true;if(m_socket){m_socket->write("cancel\n");m_socket->flush();}m_process.kill();}
    ~StartupSplashHost() override {
        if(m_process.state()!=QProcess::NotRunning){m_process.kill();m_process.waitForFinished(1000);}
    }
private:
    void sendReady(){if(m_socket){m_socket->write("ready\n");m_socket->flush();}}
    void deliver() {
        if(!m_ready || m_cancelled || m_delivered)return;
        m_delivered=true;QTimer::singleShot(0,this,[this]{if(m_done)m_done();});
    }
    QLocalServer m_server;
    QProcess m_process;
    QPointer<QLocalSocket> m_socket;
    std::function<void()> m_done;
    bool m_ready=false,m_closed=false,m_cancelled=false,m_delivered=false;
};
}

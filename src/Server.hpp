#pragma once

#include <ixwebsocket/IXWebSocketServer.h>
#include "Singleton.hpp"

class Server : public sobriety::utils::Singleton<Server> {
public:
    Server();
    ~Server();
    void startServer();
    void sendMessage(const std::string& str);
    void close();
protected:
    void onMessage(const std::string& str);

    bool m_closeCalled;
    bool m_closing;
    std::shared_ptr<ix::WebSocketServer> m_server;
};
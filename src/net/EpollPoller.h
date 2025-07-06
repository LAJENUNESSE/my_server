#pragma once

#include <vector>
#include <map>
#include <sys/epoll.h>

class Channel;
class EventLoop;

// epoll 的使用
class EpollPoller
{
public:
    EpollPoller(EventLoop *loop);
    ~EpollPoller();

    void poll(int timeoutMs, std::vector<Channel *> *activeChannels);
    void updateChannel(Channel *channel);
    void removeChannel(Channel *channel);

    bool hasChannel(const Channel *channel) const;

private:
    static const int kInitEventListSize = 16;

    void fillActiveChannels(int numEvents, std::vector<Channel *> *activeChannels) const;
    void update(int operation, Channel *channel);

    using ChannelMap = std::map<int, Channel *>; // <sockfd, Channel*>
    ChannelMap channels_;                        // <-- 【关键修复】添加这个 map

    EventLoop *ownerLoop_;
    int epollfd_;
    std::vector<struct epoll_event> events_;
};
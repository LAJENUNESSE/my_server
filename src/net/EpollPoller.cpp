#include "EpollPoller.h"
#include "Channel.h"
#include "spdlog/spdlog.h"
#include <unistd.h>
#include <errno.h>
#include <cstring>

const int kNew = -1;    // channel 未添加
const int kAdded = 1;   // channel 已添加
const int kDeleted = 2; // channel 已删除

EpollPoller::EpollPoller(EventLoop *loop)
    : ownerLoop_(loop), epollfd_(epoll_create1(EPOLL_CLOEXEC)), events_(kInitEventListSize)
{
    if (epollfd_ < 0)
    {
        spdlog::critical("epoll_create error:{}", errno);
    }
}

EpollPoller::~EpollPoller()
{
    close(epollfd_);
}

void EpollPoller::poll(int timeoutMs, std::vector<Channel *> *activeChannels)
{
    int numEvents = ::epoll_wait(epollfd_, &*events_.begin(), static_cast<int>(events_.size()), timeoutMs);
    int savedErrno = errno;
    if (numEvents > 0)
    {
        fillActiveChannels(numEvents, activeChannels);
        if (numEvents == events_.size())
        {
            events_.resize(events_.size() * 2);
        }
    }
    else if (numEvents == 0)
    {
        // nothing happened
    }
    else
    {
        if (savedErrno != EINTR)
        {
            errno = savedErrno;
            spdlog::error("EPollPoller::poll() error!");
        }
    }
}

void EpollPoller::fillActiveChannels(int numEvents, std::vector<Channel *> *activeChannels) const
{
    for (int i = 0; i < numEvents; ++i)
    {
        Channel *channel = static_cast<Channel *>(events_[i].data.ptr);
        channel->set_revents(events_[i].events);
        activeChannels->push_back(channel);
    }
}

void EpollPoller::updateChannel(Channel *channel)
{
    const int index = channel->index();
    spdlog::trace("fd = {} events = {} index = {}", channel->fd(), channel->events(), index);

    if (index == kNew || index == kDeleted)
    {
        if (index == kNew)
        {
            int fd = channel->fd();
            channels_[fd] = channel;
        }
        channel->set_index(kAdded);
        update(EPOLL_CTL_ADD, channel);
    }
    else
    {
        if (channel->isNoneEvent())
        {
            update(EPOLL_CTL_DEL, channel);
            channel->set_index(kDeleted);
        }
        else
        {
            update(EPOLL_CTL_MOD, channel);
        }
    }
}

void EpollPoller::removeChannel(Channel *channel)
{
    int fd = channel->fd();
    channels_.erase(fd);

    int index = channel->index();
    if (index == kAdded)
    {
        update(EPOLL_CTL_DEL, channel);
    }
    channel->set_index(kNew);
}

void EpollPoller::update(int operation, Channel *channel)
{
    epoll_event event;
    bzero(&event, sizeof(event));
    event.events = channel->events();
    event.data.ptr = channel;

    if (::epoll_ctl(epollfd_, operation, channel->fd(), &event) < 0)
    {
        if (operation == EPOLL_CTL_DEL)
        {
            spdlog::error("epoll_ctl del error:{}", errno);
        }
        else
        {
            spdlog::critical("epoll_ctl add/mod error:{}", errno);
        }
    }
}

bool EpollPoller::hasChannel(const Channel *channel) const
{
    auto it = channels_.find(channel->fd());
    return it != channels_.end() && it->second == channel;
}
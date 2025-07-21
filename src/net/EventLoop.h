#pragma once

#include <functional>
#include <vector>
#include <atomic>
#include <memory>
#include <mutex>
#include <thread> // 【新增】

class Channel;
class EpollPoller;

class EventLoop
{
public:
    using Functor = std::function<void()>;

    EventLoop();
    ~EventLoop();

    void loop();
    void quit();

    void runInLoop(Functor cb);
    void queueInLoop(Functor cb);

    void wakeup();

    void updateChannel(Channel *channel);
    void removeChannel(Channel *channel);
    bool hasChannel(Channel *channel);

    // 【新增】判断当前线程是否是创建 EventLoop 的线程
    bool isInLoopThread() const { return threadId_ == std::this_thread::get_id(); }

private:
    void handleRead();
    void doPendingFunctors();

    std::atomic<bool> looping_;
    std::atomic<bool> quit_;

    const std::thread::id threadId_; // 【类型修改】

    std::unique_ptr<EpollPoller> poller_;

    int wakeupFd_;
    std::unique_ptr<Channel> wakeupChannel_;

    std::vector<Channel *> activeChannels_;

    std::atomic<bool> callingPendingFunctors_;
    std::vector<Functor> pendingFunctors_;
    std::mutex mutex_;
};
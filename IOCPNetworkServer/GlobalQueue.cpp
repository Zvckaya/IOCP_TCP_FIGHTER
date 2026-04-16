#include "GlobalQueue.h"
#include "JobQueue.h"

void GlobalQueue::Push(std::shared_ptr<JobQueue> jobQueue)
{
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _queue.push(std::move(jobQueue));
    }
    _cv.notify_one();
}

std::shared_ptr<JobQueue> GlobalQueue::Pop(std::stop_token stopToken)
{
    std::unique_lock<std::mutex> lock(_mutex);

    std::stop_callback cb(stopToken, [this]() { _cv.notify_all(); });

    _cv.wait(lock, [this, &stopToken]()
    {
        return !_queue.empty() || stopToken.stop_requested();
    });

    if (stopToken.stop_requested() && _queue.empty())
        return nullptr;

    auto front = std::move(_queue.front());
    _queue.pop();
    return front;
}

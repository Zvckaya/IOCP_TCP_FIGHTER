#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <queue>
#include <vector>

class Job;
class GlobalQueue;

class JobQueue : public std::enable_shared_from_this<JobQueue>
{
public:
    explicit JobQueue(GlobalQueue& globalQueue) : _globalQueue(globalQueue) {}
    void Post(std::function<void()> callback);
    void Execute(uint64_t endTick);

private:
    void Push(std::shared_ptr<Job> job);

    GlobalQueue& _globalQueue;

    std::mutex                          _jobMutex;
    std::queue<std::shared_ptr<Job>>    _jobs;
    std::atomic<int>                    _jobCount = 0;
};


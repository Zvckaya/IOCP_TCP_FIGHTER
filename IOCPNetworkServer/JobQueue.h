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

    // 콘텐츠 레이어에서 job 등록
    void DoAsync(std::function<void()> callback);

    // ImmediateThread에서 호출. endTick 초과 시 GlobalQueue에 재등록(선점)
    void Execute(uint64_t endTick);

private:
    void Push(std::shared_ptr<Job> job);

    GlobalQueue& _globalQueue;

    std::mutex                          _jobMutex;
    std::queue<std::shared_ptr<Job>>    _jobs;
    std::atomic<int>                    _jobCount = 0;
};

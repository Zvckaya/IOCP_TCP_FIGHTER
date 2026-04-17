#include "JobQueue.h"
#include "Job.h"
#include "GlobalQueue.h"

#include <Windows.h>

void JobQueue::Post(std::function<void()> callback)
{
    Push(std::make_shared<Job>(std::move(callback)));
}

void JobQueue::Push(std::shared_ptr<Job> job)
{
    const int prevCount = _jobCount.fetch_add(1);

    {
        std::lock_guard<std::mutex> lock(_jobMutex);
        _jobs.push(std::move(job));
    }

    if (prevCount == 0)
    {
        _globalQueue.Push(shared_from_this());
    }
}

void JobQueue::Execute(uint64_t endTick)
{
    while (true)
    {
        std::vector<std::shared_ptr<Job>> jobs;
        {
            std::lock_guard<std::mutex> lock(_jobMutex);
            while (!_jobs.empty())
            {
                jobs.push_back(std::move(_jobs.front()));
                _jobs.pop();
            }
        }

        const int jobCount = static_cast<int>(jobs.size());
        for (auto& job : jobs)
            job->Execute();
        if (_jobCount.fetch_sub(jobCount) == jobCount)
            return;
        if (::GetTickCount64() >= endTick)
        {
            _globalQueue.Push(shared_from_this());
            return;
        }
    }
}


#include "JobQueue.h"
#include "Job.h"
#include "GlobalQueue.h"

#include <Windows.h>

void JobQueue::DoAsync(std::function<void()> callback)
{
    Push(std::make_shared<Job>(std::move(callback)));
}

void JobQueue::Push(std::shared_ptr<Job> job)
{
    // fetch_add 먼저 → 카운트가 0이었으면 GlobalQueue에 self 등록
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
        // 현재 쌓인 job 전부 수거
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

        // 처리한 만큼 차감. 반환값(이전 값) == jobCount 이면 잔여 없음 → 종료
        if (_jobCount.fetch_sub(jobCount) == jobCount)
            return;

        // 아직 job이 남아 있는데 타임슬라이스 초과 → 선점
        if (::GetTickCount64() >= endTick)
        {
            _globalQueue.Push(shared_from_this());
            return;
        }

        // 타임슬라이스 내 → 루프 돌며 추가된 job 처리
    }
}

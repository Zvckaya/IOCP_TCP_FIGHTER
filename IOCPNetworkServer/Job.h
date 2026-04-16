#pragma once
#include <functional>

class Job
{
public:
    explicit Job(std::function<void()> callback) : _callback(std::move(callback)) {}

    void Execute() { _callback(); }

private:
    std::function<void()> _callback;
};

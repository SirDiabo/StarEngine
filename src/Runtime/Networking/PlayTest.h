#pragma once
#include <string>

class PlayTestProvider {
public:
    virtual ~PlayTestProvider() = default;

    virtual bool StartTestHost(std::string& outAddress) = 0;
    virtual bool JoinTestHost(const std::string& address) = 0;
    virtual bool IsTestSessionActive() const = 0;
    virtual void StopTestSession() = 0;
};

namespace PlayTest {
void Register(PlayTestProvider* provider);
void Unregister(PlayTestProvider* provider);
PlayTestProvider* Get();
}

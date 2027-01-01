#include "PlayTest.h"

static PlayTestProvider* registered = nullptr;

void PlayTest::Register(PlayTestProvider* provider) { registered = provider; }

void PlayTest::Unregister(PlayTestProvider* provider) {
    if (registered == provider) registered = nullptr;
}

PlayTestProvider* PlayTest::Get() { return registered; }

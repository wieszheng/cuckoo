#ifndef BUTTONMANAGER_H
#define BUTTONMANAGER_H

#include <Arduino.h>

class ButtonManager_
{
private:
    ButtonManager_() = default;

public:
    static ButtonManager_ &getInstance();

    void setup();
    void tick();
};

extern ButtonManager_ &ButtonManager;

#endif

/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

#pragma once

#include <Arduino.h>
#include "SharedElements.h" // per INSTRUMENT_MAX
#include "config.h"
#include "Functions.h"

class PerformanceLedSet
{
private:

    volatile int8_t led_activity[INSTRUMENTS]; // -2: request switch-OFF   -1: led OFF    +1: led ON   +2: request switch-ON

public:

    // Initialize every instrument LED to the inactive state.
    PerformanceLedSet();

    void Request_all_LED_switch_off(void);
    void Request_LED_switch(int instrument_id, bool on); // called by PlayersStatistics - do NOT access to Display
    int Read_LED_activity(int instrument_id); // called by main

    // Atomically snapshot and acknowledge; draw after returning.
    int Consume_LED_activity(int instrument_id);
    void Restore_all_LED(void);
};

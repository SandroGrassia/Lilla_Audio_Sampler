/*
   LILLA Audio Sampler
   Author: Sandro Grassia (info@lillasampler.it)
   www.lillasampler.com
*/

// Midi_Reader
// Credits: Francois Best (https://github.com/FortySevenEffects/arduino_midi_library/issues/165)

#include <MidiOut.h>

void MidiOut::NoteOn(const int &note, const int &velocity, const int &channel)
{
    MIDI.sendNoteOn(note, velocity, channel);
}

void MidiOut::NoteOff(const int &note, const int &velocity, const int &channel)
{
    MIDI.sendNoteOff(note, velocity, channel);
}

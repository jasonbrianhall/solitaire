/*
 * Sound effects for the SDL front end: WAV files from sound.zip (or a
 * sound folder), mixed into one SDL3 audio stream. On MS-DOS that is
 * the Sound Blaster (SET BLASTER=...); without one the game is silent.
 */
#pragma once

#include <string>
#include <vector>

enum SoundId { SND_FLIP, SND_PLACE, SND_DEAL, SND_REFILL, SND_WIN, SND_FIREWORK, SND_COUNT };

namespace sound {
// Opens the audio device and loads the sounds from zipPath, or from .wav
// files in dir if there is no zip. false: no sound (no device or no files)
bool init(const std::string &zipPath, const std::string &dir);
void shutdown();
bool available();
void setEnabled(bool on);
bool enabled();
void play(SoundId id);
}  // namespace sound

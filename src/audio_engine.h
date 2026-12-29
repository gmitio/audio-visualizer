// Playback and capture of what is playing. No drawing code.
// Call everything from the UI thread.
#pragma once
#include <memory>
#include <string>

namespace av {

enum class Source { None, File, Tone, Sweep };
enum class PlayState { Stopped, Playing, Paused };

class AudioEngine {
public:
    AudioEngine();
    ~AudioEngine();
    bool start(bool nullDevice = false);      // open the default output device
    bool openFile(const std::string& path);   // MP3, WAV (FLAC also works); starts playing
    void playTone(float hz);                  // built-in test signals
    void playSweep(float fromHz = 20, float toHz = 20000, float seconds = 10);

    void play();
    void pause();
    void stop();                              // pause and rewind
    void seek(double seconds);

    Source      source() const;
    PlayState   state() const;
    double      position() const;             // seconds
    double      duration() const;             // seconds, 0 for test signals
    std::string title() const;                // file name or test signal description
    std::string error() const;                // last failure, empty if none
    float       sampleRate() const;
    float       testFrequency() const;        // Hz sounding now, 0 if a file

    void  setVolume(float v);                 // 0..1. Views see the signal before volume.
    float volume() const;
    void  setBalance(float b);                // -1 left .. +1 right
    float balance() const;

    // Newest n frames sent to the device, oldest first. Used by Analyzer.
    void latest(float* left, float* right, int n) const;

private:
    struct Impl;
    std::unique_ptr<Impl> p;
};

} // namespace av

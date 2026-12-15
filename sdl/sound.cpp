#include "sound.h"

#include <SDL3/SDL.h>

#include <cstdio>
#include <cstring>

#include "zipfile.h"

namespace sound {

static const char *const FILES[SND_COUNT] = {"flip.wav", "place.wav", "deal.wav",
                                             "refill.wav", "win.wav", "firework.wav"};
static const int RATE = 22050;
static const int VOICES = 6;

struct Voice { const Sint16 *data = nullptr; int len = 0, pos = 0; };

static SDL_AudioStream *stream;
static std::vector<Sint16> samples[SND_COUNT];   // mono, 16-bit, RATE Hz
static Voice voices[VOICES];
static bool on = true;
static bool ready = false;
static std::vector<Sint16> mixbuf;

static void SDLCALL feed(void *, SDL_AudioStream *s, int additional, int) {
  while (additional > 0) {
    int n = additional / 2;
    if (n > 1024) n = 1024;
    if (n <= 0) break;
    mixbuf.assign(n, 0);
    for (Voice &v : voices) {
      if (!v.data) continue;
      int k = 0;
      for (; k < n && v.pos < v.len; ++k, ++v.pos) {
        int m = mixbuf[k] + v.data[v.pos];
        mixbuf[k] = (Sint16)(m > 32767 ? 32767 : (m < -32768 ? -32768 : m));
      }
      if (v.pos >= v.len) v.data = nullptr;
    }
    SDL_PutAudioStreamData(s, mixbuf.data(), n * 2);
    additional -= n * 2;
  }
}

static bool loadWav(const std::vector<uint8_t> &bytes, std::vector<Sint16> &out) {
  SDL_IOStream *io = SDL_IOFromConstMem(bytes.data(), bytes.size());
  if (!io) return false;
  SDL_AudioSpec spec;
  Uint8 *buf = nullptr;
  Uint32 len = 0;
  if (!SDL_LoadWAV_IO(io, true, &spec, &buf, &len)) return false;
  SDL_AudioSpec want = {SDL_AUDIO_S16, 1, RATE};
  Uint8 *conv = nullptr;
  int clen = 0;
  bool ok = SDL_ConvertAudioSamples(&spec, buf, (int)len, &want, &conv, &clen);
  SDL_free(buf);
  if (!ok) return false;
  out.assign((Sint16 *)conv, (Sint16 *)conv + clen / 2);
  // a little quieter: several sounds can play at once
  for (Sint16 &v : out) v = (Sint16)(v * 3 / 4);
  SDL_free(conv);
  return true;
}

static bool readFile(const std::string &path, std::vector<uint8_t> &out) {
  FILE *f = fopen(path.c_str(), "rb");
  if (!f) return false;
  fseek(f, 0, SEEK_END);
  long n = ftell(f);
  fseek(f, 0, SEEK_SET);
  out.resize(n > 0 ? n : 0);
  bool ok = n > 0 && fread(out.data(), 1, n, f) == (size_t)n;
  fclose(f);
  return ok;
}

bool init(const std::string &zipPath, const std::string &dir) {
  if (ready) return true;
  ZipFile zip;
  bool haveZip = !zipPath.empty() && zip.open(zipPath);
  int loaded = 0;
  for (int i = 0; i < SND_COUNT; ++i) {
    std::vector<uint8_t> bytes;
    bool got = haveZip ? zip.read(FILES[i], bytes) : readFile(dir + "/" + FILES[i], bytes);
    if (got && loadWav(bytes, samples[i])) ++loaded;
  }
  if (!loaded) return false;
  if (!SDL_WasInit(SDL_INIT_AUDIO) && !SDL_InitSubSystem(SDL_INIT_AUDIO)) return false;
  SDL_AudioSpec spec = {SDL_AUDIO_S16, 1, RATE};
  stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, feed, nullptr);
  if (!stream) {
    printf("Sound: %s\n", SDL_GetError());
    return false;
  }
  SDL_ResumeAudioStreamDevice(stream);
  ready = true;
  return true;
}

void shutdown() {
  if (stream) SDL_DestroyAudioStream(stream);
  stream = nullptr;
  ready = false;
}

bool available() { return ready; }
void setEnabled(bool e) { on = e; }
bool enabled() { return on; }

void play(SoundId id) {
  if (!ready || !on || id < 0 || id >= SND_COUNT || samples[id].empty()) return;
  SDL_LockAudioStream(stream);
  Voice *v = &voices[0];
  for (Voice &c : voices) {
    if (!c.data) { v = &c; break; }
    if (c.pos > v->pos) v = &c;   // all busy: replace the one furthest along
  }
  v->data = samples[id].data();
  v->len = (int)samples[id].size();
  v->pos = 0;
  SDL_UnlockAudioStream(stream);
}

}  // namespace sound

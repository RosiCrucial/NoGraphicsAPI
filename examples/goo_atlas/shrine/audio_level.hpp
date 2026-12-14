struct SceneMicrophone
{
    SDL_AudioStream* stream = nullptr;
    Uint64 next_sample = 0;
    bool failed = false;

    ~SceneMicrophone() { stop(); }

    void start()
    {
        if (stream || failed) return;
        SDL_AudioSpec spec{};
        spec.format = SDL_AUDIO_S16;
        spec.channels = 1;
        spec.freq = 16000;
        if (SDL_InitSubSystem(SDL_INIT_AUDIO)) {
            stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_RECORDING, &spec, nullptr, nullptr);
            if (stream && !SDL_ResumeAudioStreamDevice(stream)) {
                SDL_DestroyAudioStream(stream);
                stream = nullptr;
            }
            if (!stream) SDL_QuitSubSystem(SDL_INIT_AUDIO);
        }
        failed = stream == nullptr;
        next_sample = SDL_GetTicks() + 30;
    }

    void stop()
    {
        if (stream) {
            SDL_DestroyAudioStream(stream);
            SDL_QuitSubSystem(SDL_INIT_AUDIO);
        }
        stream = nullptr;
        failed = false;
        next_sample = 0;
    }

    // Only the elapsed sample count and the level reach the scene driver.
    int read(float& level)
    {
        Sint16 buffer[2048];
        int count = 0, peak = 0;
        // Bound work per update; leave any remaining audio for the following sample.
        for (int batch = 0; batch < 8; ++batch) {
            int bytes = SDL_GetAudioStreamData(stream, buffer, sizeof(buffer));
            if (bytes < 0) return -1;
            for (int i = 0; i < bytes / 2; ++i) {
                int value = buffer[i] >= 0 ? int(buffer[i]) : -int(buffer[i]);
                if (value > peak) peak = value;
            }
            count += bytes / 2;
            if (bytes < int(sizeof(buffer))) break;
        }
        level = float(peak) / 32768.f;
        next_sample = SDL_GetTicks() + 30;
        return count;
    }
};

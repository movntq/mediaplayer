/// @file mediaplayer.ffmpeg — инфраструктурный слой: C API libav через GMF + RAII,
/// конвейер из 5 потоков, bounded queues, A/V sync. Реализует порты application.
export module mediaplayer.ffmpeg;
export import :error;
export import :raii;
export import :queue;
//export import :convert;
export import :backend;
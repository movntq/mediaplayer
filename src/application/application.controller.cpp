module;
#include <algorithm>
#include <cstddef>
#include <expected>
#include <optional>
#include <utility>
module mediaplayer.application;
import mediaplayer.domain;

namespace mp::application {
	using domain::PlaybackState;
	using domain::RepeatMode;

	PlaybackController::PlaybackController(IMediaBackend& b, IAudioSink& a,
	                                       playlist::PlaylistStore& s, ControllerEvents ev)
		: m_backend(b), m_audio(a), m_store(s), m_events(std::move(ev)) {}

	void PlaybackController::setState(PlaybackState s) {
		m_state = s;
		if (m_events.onState)
			m_events.onState(s);
	}

	domain::Result<void> PlaybackController::openIndex(int index, std::optional<double> resumePos,
	                                                   bool hw) {
		if (index < 0 || std::cmp_greater_equal(index, m_store.tracks().size()))
			return domain::fail<void>(domain::ErrorCode::Invalid, "Track index out of range");
		m_hw = hw;
		const int old = m_current;
		const double oldPos = old >= 0 ? m_backend.position() : 0.0;
		m_backend.stop();
		m_audio.flush();
		const auto& track = m_store.tracks()[static_cast<std::size_t>(index)];
		auto info = m_backend.open(track.path, hw);
		if (!info) {
			setState(PlaybackState::Stopped);
			if (m_events.onError)
				m_events.onError(info.error());
			return std::unexpected(info.error());
		}
		m_current = index;
		m_backend.start();
		if (resumePos && *resumePos > 1.0 && *resumePos < info->duration - 2.0)
			m_backend.seek(*resumePos);
		m_audio.setVolume(m_muted ? 0.0 : m_volume);
		setState(PlaybackState::Playing);
		if (m_events.onTrackChanged)
			m_events.onTrackChanged(old, oldPos, index);
		return {};
	}

	void PlaybackController::playPause() {
		switch (m_state) {
		case PlaybackState::Stopped:
			if (m_current < 0 && !m_store.tracks().empty())
				m_current = 0;
			if (m_current >= 0)
				(void)openIndex(m_current, std::nullopt, m_hw);
			break;
		case PlaybackState::Playing:
			m_backend.pause();
			setState(PlaybackState::Paused);
			break;
		case PlaybackState::Paused:
			m_backend.resume();
			setState(PlaybackState::Playing);
			break;
		}
	}

	void PlaybackController::stop() {
		m_backend.stop();
		m_audio.flush();
		setState(PlaybackState::Stopped);
	}

	domain::Result<void> PlaybackController::advance(int dir, bool automatic) {
		const int n = static_cast<int>(m_store.tracks().size());
		if (n == 0) {
			stop();
			return {};
		}

		int idx = m_current < 0 ? 0 : m_current + dir;
		if (automatic && m_repeat == RepeatMode::One) {
			m_backend.seek(0.0);
			return {};
		}
		if (idx >= n) {
			if (automatic && m_repeat == RepeatMode::Off) {
				stop();
				return {};
			}
			idx = 0;
		}
		if (idx < 0)
			idx = n - 1;
		return openIndex(idx, std::nullopt, m_hw);
	}

	void PlaybackController::next() {
		(void)advance(+1, false);
	}
	void PlaybackController::previous() {
		if (m_backend.position() > 3.0) {
			m_backend.seek(0.0);
			return;
		}
		(void)advance(-1, false);
	}

	void PlaybackController::seekTo(double s) {
		m_backend.seek(std::clamp(s, 0.0, m_backend.duration()));
	}
	void PlaybackController::seekBy(double d) {
		seekTo(m_backend.position() + d);
	}
	void PlaybackController::setSpeed(double s) {
		m_backend.setSpeed(std::clamp(s, 0.25, 4.0));
	}
	void PlaybackController::setVolume(double v) {
		m_volume = std::clamp(v, 0.0, 1.0);
		m_audio.setVolume(m_muted ? 0.0 : m_volume);
	}
	void PlaybackController::setMuted(bool m) {
		m_muted = m;
		m_audio.setVolume(m_muted ? 0.0 : m_volume);
	}

	void PlaybackController::setAB(double a, double b) {
		if (a >= 0 && b > a)
			m_ab = std::pair{a, b};
		else if (m_events.onError)
			m_events.onError(
				domain::makeError(domain::ErrorCode::Invalid, "A-B loop: require 0 <= A < B"));
	}

	double PlaybackController::tick() {
		if (m_state != PlaybackState::Playing)
			return m_backend.position();
		const double pos = m_backend.position();
		if (m_ab && pos >= m_ab->second - 0.02) {
			m_backend.seek(m_ab->first);
			return m_ab->first;
		}
		if (m_backend.eofReached())
			(void)advance(+1, true);
		return pos;
	}
} // namespace mp::application

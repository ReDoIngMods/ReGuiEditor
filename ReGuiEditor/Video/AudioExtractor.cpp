#include "AudioExtractor.hpp"

#include <Base/Log/LogCategory.hpp>
#include <Base/Log/Logger.hpp>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libavutil/samplefmt.h>
#include <libswresample/swresample.h>
}

#include <algorithm>
#include <array>
#include <cstring>

namespace {
	// The sample rates the bank format has that suit speech and music.
	constexpr std::array<int, 8> SUPPORTED_RATES = { 8000, 11025, 16000, 22050, 24000, 32000, 44100, 48000 };

	int chooseRate(int sourceRate, int limit) {
		const int wanted = std::min(sourceRate, limit);
		int best = SUPPORTED_RATES.front();
		for (const int rate : SUPPORTED_RATES) {
			if (rate <= wanted)
				best = rate;
		}

		return best;
	}

	struct Closer {
		AVFormatContext*& format;
		AVCodecContext*& codec;
		SwrContext*& resampler;
		AVFrame*& frame;
		AVPacket*& packet;
		~Closer() {
			av_frame_free(&frame);
			av_packet_free(&packet);
			swr_free(&resampler);
			avcodec_free_context(&codec);
			avformat_close_input(&format);
		}
	};
}

video::AudioResultKind video::extractAudio(const std::string& utf8Path, const ConvertSettings& settings, AudioData& output, std::string& error) {
	AVFormatContext* format = nullptr;
	AVCodecContext* codec = nullptr;
	SwrContext* resampler = nullptr;
	AVFrame* frame = nullptr;
	AVPacket* packet = nullptr;
	Closer closer{ format, codec, resampler, frame, packet };

	if (avformat_open_input(&format, utf8Path.c_str(), nullptr, nullptr) < 0 || avformat_find_stream_info(format, nullptr) < 0) {
		error = "Could not open " + utf8Path;
		return AudioResultKind::Failed;
	}

	const int streamIndex = av_find_best_stream(format, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
	if (streamIndex < 0)
		return AudioResultKind::NoAudio;

	const AVStream* stream = format->streams[streamIndex];
	const AVCodec* decoder = avcodec_find_decoder(stream->codecpar->codec_id);
	if (!decoder) {
		error = "No decoder for the audio codec";
		return AudioResultKind::Failed;
	}

	codec = avcodec_alloc_context3(decoder);
	if (!codec || avcodec_parameters_to_context(codec, stream->codecpar) < 0 || avcodec_open2(codec, decoder, nullptr) < 0) {
		error = "Could not open the audio decoder";
		return AudioResultKind::Failed;
	}

	const int sourceChannels = codec->ch_layout.nb_channels;
	const int channels = settings.audioChannels == "mono" || sourceChannels == 1 ? 1 : 2;
	const int rate = chooseRate(codec->sample_rate, settings.audioSampleRate);

	AVChannelLayout layout = {};
	av_channel_layout_default(&layout, channels);
	if (swr_alloc_set_opts2(&resampler, &layout, AV_SAMPLE_FMT_S16, rate, &codec->ch_layout, codec->sample_fmt, codec->sample_rate, 0, nullptr) < 0 || swr_init(resampler) < 0) {
		av_channel_layout_uninit(&layout);
		error = "Could not set up the audio resampler";
		return AudioResultKind::Failed;
	}

	av_channel_layout_uninit(&layout);

	frame = av_frame_alloc();
	packet = av_packet_alloc();

	std::vector<int16_t> pcm;
	std::vector<int16_t> chunk;
	const auto convert = [&](const uint8_t** input, int inputSamples) -> void {
		const int capacity = swr_get_out_samples(resampler, inputSamples);
		if (capacity <= 0)
			return;

		chunk.resize(static_cast<size_t>(capacity) * static_cast<size_t>(channels));
		uint8_t* outputPlanes[1] = { reinterpret_cast<uint8_t*>(chunk.data()) };
		const int produced = swr_convert(resampler, outputPlanes, capacity, input, inputSamples);
		if (produced > 0)
			pcm.insert(pcm.end(), chunk.begin(), chunk.begin() + static_cast<ptrdiff_t>(produced) * channels);
	};

	const auto drain = [&]() -> void {
		while (avcodec_receive_frame(codec, frame) == 0) {
			convert(const_cast<const uint8_t**>(frame->extended_data), frame->nb_samples);
			av_frame_unref(frame);
		}
	};

	while (av_read_frame(format, packet) >= 0) {
		if (packet->stream_index == streamIndex && avcodec_send_packet(codec, packet) >= 0)
			drain();

		av_packet_unref(packet);
	}

	(void)avcodec_send_packet(codec, nullptr);
	drain();
	convert(nullptr, 0); // Flushes the resampler.

	if (pcm.empty())
		return AudioResultKind::NoAudio;

	// Cut to the converted range.
	const size_t frames = pcm.size() / static_cast<size_t>(channels);
	const size_t first = std::min(frames, static_cast<size_t>(std::max(0.0, settings.startSeconds) * rate));
	size_t last = frames;
	if (settings.endSeconds > settings.startSeconds)
		last = std::min(frames, static_cast<size_t>(settings.endSeconds * rate));

	if (last <= first)
		return AudioResultKind::NoAudio;

	output.pcm.assign(pcm.begin() + static_cast<ptrdiff_t>(first) * channels, pcm.begin() + static_cast<ptrdiff_t>(last) * channels);
	output.sampleRate = rate;
	output.channels = channels;
	output.duration = static_cast<double>(last - first) / rate;
	return AudioResultKind::Ok;
}

std::vector<uint8_t> video::makeWav(const AudioData& audio) {
	const uint32_t dataSize = static_cast<uint32_t>(audio.pcm.size() * 2);
	std::vector<uint8_t> wav;
	wav.reserve(44 + dataSize);

	const auto put32 = [&](uint32_t value) -> void { for (int shift = 0; shift < 32; shift += 8) wav.push_back(static_cast<uint8_t>(value >> shift)); };
	const auto put16 = [&](uint32_t value) -> void { wav.push_back(static_cast<uint8_t>(value)); wav.push_back(static_cast<uint8_t>(value >> 8)); };
	const auto putText = [&](const char* text) -> void { wav.insert(wav.end(), text, text + 4); };

	putText("RIFF");
	put32(36 + dataSize);
	putText("WAVE");
	putText("fmt ");
	put32(16);
	put16(1);
	put16(static_cast<uint32_t>(audio.channels));
	put32(static_cast<uint32_t>(audio.sampleRate));
	put32(static_cast<uint32_t>(audio.sampleRate * audio.channels * 2));
	put16(static_cast<uint32_t>(audio.channels * 2));
	put16(16);
	putText("data");
	put32(dataSize);

	const size_t start = wav.size();
	wav.resize(start + dataSize);
	std::memcpy(wav.data() + start, audio.pcm.data(), dataSize);
	return wav;
}
